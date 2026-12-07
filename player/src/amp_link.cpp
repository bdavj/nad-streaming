#include "amp_link.h"

#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>

int AmpLink::open_uart(const std::string& path) {
  int fd = ::open(path.c_str(), O_RDWR | O_NOCTTY);
  if (fd < 0) return -1;
  if (isatty(fd)) {
    termios tio{};
    if (tcgetattr(fd, &tio) != 0) {
      ::close(fd);
      return -1;
    }
    cfmakeraw(&tio);
    cfsetispeed(&tio, B115200);
    cfsetospeed(&tio, B115200);
    tio.c_cflag |= (CLOCAL | CREAD);
    tio.c_cflag &= ~static_cast<tcflag_t>(CRTSCTS);
    tio.c_cc[VMIN] = 1;
    tio.c_cc[VTIME] = 0;
    if (tcsetattr(fd, TCSANOW, &tio) != 0) {
      ::close(fd);
      return -1;
    }
  }
  return fd;
}

AmpLink::AmpLink(int fd, std::chrono::milliseconds min_gap) : fd_(fd), min_gap_(min_gap) {}

AmpLink::~AmpLink() {
  stop();
  if (fd_ >= 0) ::close(fd_);
}

void AmpLink::start() {
  if (running_.exchange(true)) return;
  alive_ = true;
  reader_ = std::thread([this] { reader_loop(); });
}

void AmpLink::stop() {
  running_ = false;
  if (reader_.joinable()) reader_.join();
}

void AmpLink::enqueue(std::string key, std::string wire, bool is_query) {
  std::lock_guard<std::mutex> lk(mu_);
  for (auto& p : outq_) {
    if (p.is_query == is_query && p.key == key) {
      p.wire = std::move(wire);
      return;
    }
  }
  outq_.push_back({std::move(key), std::move(wire), is_query});
}

void AmpLink::send(std::string_view key, std::string_view value) {
  std::string k = strip_control(key), v = strip_control(value);
  std::string wire = format_set(k, v);
  enqueue(std::move(k), std::move(wire), false);
}

void AmpLink::query(std::string_view key) {
  std::string k = strip_control(key);
  std::string wire = format_query(k);
  enqueue(std::move(k), std::move(wire), true);
}

AmpState AmpLink::state() const {
  std::lock_guard<std::mutex> lk(mu_);
  return state_;
}

std::vector<AmpMessage> AmpLink::take_messages() {
  std::lock_guard<std::mutex> lk(mu_);
  std::vector<AmpMessage> out;
  out.swap(inbox_);
  return out;
}

void AmpLink::pump(std::chrono::steady_clock::time_point now) {
  Pending item;
  {
    std::lock_guard<std::mutex> lk(mu_);
    if (outq_.empty()) return;
    if (last_write_ && now - *last_write_ < min_gap_) return;
    item = std::move(outq_.front());
    outq_.pop_front();
    last_write_ = now;
  }
  int err = 0;
  bool ok = write_all(item.wire, &err);
  std::lock_guard<std::mutex> lk(mu_);
  if (ok) {
    write_failing_ = false;
    return;
  }
  if (!write_failing_) {
    write_failing_ = true;
    std::fprintf(stderr, "amp: write failed (%s); will retry\n", std::strerror(err));
  }
  for (const auto& p : outq_)
    if (p.is_query == item.is_query && p.key == item.key) return;  // newer value wins
  outq_.push_front(std::move(item));
}

bool AmpLink::write_all(const std::string& data, int* err) {
  size_t off = 0;
  int stalls = 0;
  while (off < data.size()) {
    ssize_t n = write_fn_ ? write_fn_(fd_, data.data() + off, data.size() - off)
                         : ::write(fd_, data.data() + off, data.size() - off);
    if (n > 0) {
      off += static_cast<size_t>(n);
      stalls = 0;
    } else if (n < 0 && errno == EINTR) {
      continue;
    } else if (n < 0 && errno == EAGAIN) {
      if (++stalls > 50) {
        *err = EAGAIN;
        return false;
      }  // ~500 ms without progress: give up on this message
      pollfd p{fd_, POLLOUT, 0};
      ::poll(&p, 1, 10);
    } else {
      *err = errno;
      return false;
    }
  }
  return true;
}

void AmpLink::apply(const AmpMessage& m) {
  if (m.key == "Main.Power") {
    if (m.value == "On") state_.power = true;
    else if (m.value == "Off") state_.power = false;
  } else if (m.key == "Main.Source") {
    char* end = nullptr;
    long v = std::strtol(m.value.c_str(), &end, 10);
    if (end != m.value.c_str() && *end == '\0') state_.source = static_cast<int>(v);
  } else if (m.key == "Main.Volume") {
    char* end = nullptr;
    double v = std::strtod(m.value.c_str(), &end);
    if (end != m.value.c_str() && *end == '\0') state_.volume_db = v;
  } else if (m.key == "Main.Mute") {
    if (m.value == "On") state_.muted = true;
    else if (m.value == "Off") state_.muted = false;
  }
}

void AmpLink::reader_loop() {
  LineSplitter splitter;
  char buf[256];
  while (running_) {
    pollfd p{fd_, POLLIN, 0};
    int r = ::poll(&p, 1, 200);
    if (r < 0) {
      if (errno == EINTR) continue;
      break;
    }
    if (r == 0) continue;
    if (p.revents & POLLIN) {
      ssize_t n = ::read(fd_, buf, sizeof buf);
      if (n > 0) {
        auto msgs = splitter.feed(std::string_view(buf, static_cast<size_t>(n)));
        if (!msgs.empty()) {
          std::lock_guard<std::mutex> lk(mu_);
          for (auto& m : msgs) {
            apply(m);
            inbox_.push_back(std::move(m));
          }
        }
        continue;
      }
      if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
      break;  // EOF or hard error
    }
    if (p.revents & (POLLHUP | POLLERR | POLLNVAL)) break;
  }
  if (running_) std::fprintf(stderr, "amp: UART reader stopped (EOF or error)\n");
  alive_ = false;
}
