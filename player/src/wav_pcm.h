#pragma once
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <string>

#include "pcm_device.h"

// File-backed PcmDevice for tests and bring-up: writes a RIFF/WAV.
// S24_LE frames (24 bits in int32) are stored as 32-bit PCM, shifted into the top bits.
// Fast mode never blocks and reports delay 0. Realtime mode behaves like a DAC with a
// buffer_ms buffer drained at the sample rate: write() blocks (up to its timeout) for space
// and delay_frames() reports what is still "queued". A sendspin player needs realtime mode,
// or the library's sync task free-runs.
class WavPcm : public PcmDevice {
 public:
  explicit WavPcm(std::string path, bool realtime = false, uint32_t buffer_ms = 150);
  ~WavPcm() override;
  bool open(uint32_t rate, PcmFormat fmt) override;
  void close() override;
  void drain() override;
  bool is_open() const override { return f_ != nullptr; }
  long write(const void* frames, size_t n, int timeout_ms) override;
  long delay_frames() override;
  bool recover(long) override { return true; }

 private:
  void finalize();
  void advance();  // realtime: drain the virtual buffer by the time elapsed
  long write_file(const void* frames, size_t n);
  std::string path_;
  bool realtime_;
  uint32_t buffer_ms_;
  uint32_t rate_ = 0;
  uint64_t queued_ = 0;  // realtime: frames written but not yet "played"
  std::chrono::steady_clock::time_point anchor_;
  double carry_ = 0;     // fractional frames played
  FILE* f_ = nullptr;
  PcmFormat fmt_ = PcmFormat::S16_LE;
  uint64_t data_bytes_ = 0;
};
