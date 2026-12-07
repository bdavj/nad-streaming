#include "wav_pcm.h"

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <thread>
#include <vector>

namespace {
void put32(uint8_t* p, uint32_t v) {
  for (int i = 0; i < 4; ++i) p[i] = uint8_t(v >> (8 * i));
}
void put16(uint8_t* p, uint16_t v) {
  p[0] = uint8_t(v);
  p[1] = uint8_t(v >> 8);
}
}  // namespace

WavPcm::WavPcm(std::string path, bool realtime, uint32_t buffer_ms)
    : path_(std::move(path)), realtime_(realtime), buffer_ms_(buffer_ms) {}
WavPcm::~WavPcm() { close(); }

bool WavPcm::open(uint32_t rate, PcmFormat fmt) {
  close();
  f_ = std::fopen(path_.c_str(), "wb");
  if (!f_) return false;
  fmt_ = fmt;
  data_bytes_ = 0;
  rate_ = rate;
  queued_ = 0;
  carry_ = 0;
  anchor_ = std::chrono::steady_clock::now();
  const uint16_t bits = fmt == PcmFormat::S16_LE ? 16 : 32;
  const uint16_t align = 2 * bits / 8;
  uint8_t h[44] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ',
                   16, 0, 0, 0, 1, 0, 2, 0};
  put32(h + 24, rate);
  put32(h + 28, rate * align);
  put16(h + 32, align);
  put16(h + 34, bits);
  h[36] = 'd'; h[37] = 'a'; h[38] = 't'; h[39] = 'a';
  std::fwrite(h, 1, sizeof h, f_);
  return true;
}

void WavPcm::finalize() {
  if (!f_) return;
  uint8_t b[4];
  put32(b, uint32_t(data_bytes_));
  std::fseek(f_, 40, SEEK_SET);
  std::fwrite(b, 1, 4, f_);
  put32(b, uint32_t(36 + data_bytes_));
  std::fseek(f_, 4, SEEK_SET);
  std::fwrite(b, 1, 4, f_);
}

void WavPcm::drain() { if (f_) std::fflush(f_); }

void WavPcm::close() {
  if (!f_) return;
  finalize();
  std::fclose(f_);
  f_ = nullptr;
}

void WavPcm::advance() {
  auto now = std::chrono::steady_clock::now();
  carry_ += std::chrono::duration<double>(now - anchor_).count() * rate_;
  anchor_ = now;
  auto played = static_cast<uint64_t>(carry_);
  carry_ -= static_cast<double>(played);
  queued_ -= std::min(queued_, played);
  if (queued_ == 0) carry_ = 0;  // underrun: the virtual DAC idles, no credit builds up
}

long WavPcm::delay_frames() {
  if (!realtime_ || !f_) return 0;
  advance();
  return static_cast<long>(queued_);
}

long WavPcm::write(const void* frames, size_t n, int timeout_ms) {
  if (!f_) return -EBADF;
  if (!realtime_) return write_file(frames, n);
  using namespace std::chrono;
  const uint64_t cap = uint64_t(rate_) * buffer_ms_ / 1000;
  const auto deadline = steady_clock::now() + milliseconds(std::max(timeout_ms, 0));
  const auto* p = static_cast<const uint8_t*>(frames);
  const size_t frame_bytes = fmt_ == PcmFormat::S16_LE ? 4 : 8;
  size_t done = 0;
  while (done < n) {
    advance();
    size_t room = queued_ < cap ? size_t(cap - queued_) : 0;
    if (room > 0) {
      size_t k = std::min(room, n - done);
      write_file(p + done * frame_bytes, k);
      queued_ += k;
      done += k;
      continue;
    }
    auto now = steady_clock::now();
    if (now >= deadline) break;
    auto wait = std::min<steady_clock::duration>(milliseconds(5), deadline - now);
    std::this_thread::sleep_for(wait);
  }
  return long(done);
}

long WavPcm::write_file(const void* frames, size_t n) {
  if (fmt_ == PcmFormat::S16_LE) {
    std::fwrite(frames, 4, n, f_);
    data_bytes_ += n * 4;
  } else {
    const int32_t* s = static_cast<const int32_t*>(frames);
    std::vector<uint8_t> buf(n * 8);
    for (size_t i = 0; i < n * 2; ++i) put32(buf.data() + i * 4, uint32_t(s[i]) << 8);
    std::fwrite(buf.data(), 1, buf.size(), f_);
    data_bytes_ += buf.size();
  }
  return long(n);
}
