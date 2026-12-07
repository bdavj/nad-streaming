#include <gtest/gtest.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>

#include <chrono>
#include <string>
#include <thread>

#if defined(__APPLE__)
#include <util.h>
#else
#include <pty.h>
#endif

#include "amp_link.h"

using namespace std::chrono;

namespace {

struct Pty {
  int master = -1, slave = -1;
  Pty() {
    termios tio{};
    cfmakeraw(&tio);
    EXPECT_EQ(openpty(&master, &slave, nullptr, &tio, nullptr), 0);
  }
  ~Pty() {
    if (slave >= 0) close(slave);
    if (master >= 0) close(master);  // normally owned (closed) by AmpLink
  }
  // Read from the slave until `want` bytes or timeout; then linger briefly to catch extras.
  std::string read_slave(size_t want, milliseconds timeout = milliseconds(1000),
                         milliseconds linger = milliseconds(60)) {
    std::string out;
    auto deadline = steady_clock::now() + timeout;
    bool lingering = false;
    while (true) {
      auto now = steady_clock::now();
      if (!lingering && out.size() >= want) {
        lingering = true;
        deadline = now + linger;
      }
      if (now >= deadline) break;
      pollfd p{slave, POLLIN, 0};
      int ms = static_cast<int>(duration_cast<milliseconds>(deadline - now).count());
      if (poll(&p, 1, ms) > 0 && (p.revents & POLLIN)) {
        char buf[256];
        ssize_t n = read(slave, buf, sizeof buf);
        if (n > 0) out.append(buf, static_cast<size_t>(n));
      }
    }
    return out;
  }
};

}  // namespace

TEST(AmpLink, ParsesStateFromAmp) {
  Pty pty;
  AmpLink link(pty.master);
  pty.master = -1;  // ownership transferred
  link.start();
  std::string in = "\rMain.Power=On\r\rMain.Source=9\r\rMain.Volume=-56.0\r\rMain.Mute=Off\r";
  ASSERT_EQ(write(pty.slave, in.data(), in.size()), static_cast<ssize_t>(in.size()));

  auto deadline = steady_clock::now() + seconds(1);
  AmpState s;
  while (steady_clock::now() < deadline) {
    s = link.state();
    if (s.power && s.source && s.volume_db && s.muted) break;
    std::this_thread::sleep_for(milliseconds(5));
  }
  link.stop();
  ASSERT_TRUE(s.power && s.source && s.volume_db && s.muted);
  EXPECT_TRUE(*s.power);
  EXPECT_EQ(*s.source, 9);
  EXPECT_DOUBLE_EQ(*s.volume_db, -56.0);
  EXPECT_FALSE(*s.muted);
  EXPECT_EQ(link.take_messages().size(), 4u);
}

TEST(AmpLink, CoalescesAndOrders) {
  Pty pty;
  AmpLink link(pty.master);
  pty.master = -1;
  link.send("Main.Power", "On");
  link.send("UI.Title", "a");
  link.send("UI.Title", "b");
  auto t = steady_clock::now();
  for (int i = 0; i < 3; ++i) link.pump(t + milliseconds(50 * i));
  {
    const std::string want = "\rMain.Power=On\r\rUI.Title=b\r";
    EXPECT_EQ(pty.read_slave(want.size()), want);
  }
}

TEST(AmpLink, RateLimited) {
  Pty pty;
  AmpLink link(pty.master);
  pty.master = -1;
  link.send("Main.Power", "On");
  link.send("UI.Title", "a");
  auto t = steady_clock::now();
  link.pump(t);
  link.pump(t + milliseconds(10));
  {
    const std::string want = "\rMain.Power=On\r";
    EXPECT_EQ(pty.read_slave(want.size()), want);
  }
}

TEST(AmpLink, SendStripsLineBreaks) {
  Pty pty;
  AmpLink link(pty.master);
  pty.master = -1;
  link.send("UI.Title", "x\rMain.Power=Off");
  link.pump(steady_clock::now());
  {
    const std::string want = "\rUI.Title=x Main.Power=Off\r";
    EXPECT_EQ(pty.read_slave(want.size()), want);
  }
}

TEST(AmpLink, QueryIsFormattedAndStripped) {
  Pty pty;
  AmpLink link(pty.master);
  pty.master = -1;
  link.query("Main.Vol\nume");
  link.pump(steady_clock::now());
  {
    const std::string want = "\rMain.Vol ume?\r";
    EXPECT_EQ(pty.read_slave(want.size()), want);
  }
}

TEST(AmpLink, RequeuesOnWriteFailure) {
  Pty pty;
  AmpLink link(pty.master);
  pty.master = -1;
  bool fail = true;
  link.set_write_fn([&](int fd, const void* b, size_t n) -> ssize_t {
    if (fail) {
      errno = EIO;
      return -1;
    }
    return ::write(fd, b, n);
  });
  link.send("Main.Power", "On");
  link.send("Main.Volume", "-40");
  auto t = steady_clock::now();
  link.pump(t);  // fails, requeued at front
  link.send("Main.Power", "Off");  // newer value supersedes the failed one
  fail = false;
  link.pump(t + milliseconds(10));  // within min_gap: nothing
  link.pump(t + milliseconds(60));
  link.pump(t + milliseconds(120));
  link.pump(t + milliseconds(180));
  // Power was requeued at the front; the newer value coalesces into it in place.
  const std::string want = "\rMain.Power=Off\r\rMain.Volume=-40\r";
  EXPECT_EQ(pty.read_slave(want.size()), want);
}

TEST(AmpLink, RetriesFailedWriteInOrder) {
  Pty pty;
  AmpLink link(pty.master);
  pty.master = -1;
  bool fail = true;
  link.set_write_fn([&](int fd, const void* b, size_t n) -> ssize_t {
    if (fail) {
      errno = EIO;
      return -1;
    }
    return ::write(fd, b, n);
  });
  link.send("Main.Power", "On");
  link.send("UI.Title", "a");
  auto t = steady_clock::now();
  link.pump(t);
  fail = false;
  link.pump(t + milliseconds(60));
  link.pump(t + milliseconds(120));
  const std::string want = "\rMain.Power=On\r\rUI.Title=a\r";
  EXPECT_EQ(pty.read_slave(want.size()), want);
}

TEST(AmpLink, AliveUntilPeerHangsUp) {
  Pty pty;
  AmpLink link(pty.master);
  pty.master = -1;
  EXPECT_FALSE(link.alive());  // not started
  link.start();
  EXPECT_TRUE(link.alive());
  close(pty.slave);  // the other end goes away: reader sees HUP/EOF/EIO
  pty.slave = -1;
  auto deadline = steady_clock::now() + seconds(2);
  while (link.alive() && steady_clock::now() < deadline) std::this_thread::sleep_for(milliseconds(5));
  EXPECT_FALSE(link.alive());
  link.stop();
  EXPECT_FALSE(link.alive());
}
