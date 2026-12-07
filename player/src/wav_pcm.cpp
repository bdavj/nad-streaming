#include "wav_pcm.h"

#include <cerrno>
#include <cstdint>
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

WavPcm::WavPcm(std::string path) : path_(std::move(path)) {}
WavPcm::~WavPcm() { close(); }

bool WavPcm::open(uint32_t rate, PcmFormat fmt) {
  close();
  f_ = std::fopen(path_.c_str(), "wb");
  if (!f_) return false;
  fmt_ = fmt;
  data_bytes_ = 0;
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

long WavPcm::write(const void* frames, size_t n, int) {
  if (!f_) return -EBADF;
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
