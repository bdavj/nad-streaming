#pragma once
#include <cstdio>
#include <string>

#include "pcm_device.h"

// File-backed PcmDevice for tests and bring-up: writes a RIFF/WAV, never blocks, delay 0.
// S24_LE frames (24 bits in int32) are stored as 32-bit PCM, shifted into the top bits.
class WavPcm : public PcmDevice {
 public:
  explicit WavPcm(std::string path);
  ~WavPcm() override;
  bool open(uint32_t rate, PcmFormat fmt) override;
  void close() override;
  void drain() override;
  bool is_open() const override { return f_ != nullptr; }
  long write(const void* frames, size_t n, int timeout_ms) override;
  long delay_frames() override { return 0; }
  bool recover(long) override { return true; }

 private:
  void finalize();
  std::string path_;
  FILE* f_ = nullptr;
  PcmFormat fmt_ = PcmFormat::S16_LE;
  uint64_t data_bytes_ = 0;
};
