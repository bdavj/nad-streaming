#pragma once
#include <cstddef>
#include <cstdint>

enum class PcmFormat { S16_LE, S24_LE };  // S24_LE = 24 bits in an int32 container

// A 2-channel interleaved PCM output.
struct PcmDevice {
  virtual ~PcmDevice() = default;
  virtual bool open(uint32_t rate, PcmFormat fmt) = 0;
  virtual void close() = 0;  // drop pending
  virtual void drain() = 0;  // play out pending, then stop
  virtual bool is_open() const = 0;
  // Frames written, or -errno (-EPIPE underrun). May return 0 on timeout.
  virtual long write(const void* frames, size_t n, int timeout_ms) = 0;
  virtual long delay_frames() = 0;       // frames queued ahead of the DAC
  virtual bool recover(long err) = 0;    // re-prepare after -EPIPE
};
