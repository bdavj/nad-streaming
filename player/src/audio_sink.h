#pragma once
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <span>
#include <vector>

#include <sendspin/player_role.h>

#include "pcm_device.h"

// Bridges sendspin-cpp's on_audio_output() to a PcmDevice at the stream's native rate.
// write() runs on the sync thread; stop() may be called from any thread (serialized by a mutex;
// write is bounded by its timeout).
class AudioSink {
 public:
  AudioSink(PcmDevice& dev, std::function<int64_t()> now_us,
            std::function<void(uint32_t frames, int64_t finish_us)> notify);

  // Returns bytes consumed (whole frames). Unplayable input is dropped and counted as consumed.
  size_t write(std::span<const uint8_t> pcm, const sendspin::AudioFormat& fmt, uint32_t timeout_ms);
  void stop();  // stream ended/deactivated: drop pending audio and close (any thread)

 private:
  struct Cur {
    uint32_t rate;
    PcmFormat fmt;
    bool operator==(const Cur&) const = default;
  };
  void report(uint32_t frames);

  PcmDevice& dev_;
  std::mutex mu_;
  std::function<int64_t()> now_us_;
  std::function<void(uint32_t, int64_t)> notify_;
  std::optional<Cur> cur_;
  std::optional<sendspin::AudioFormat> bad_fmt_;   // last rejected format (log once)
  std::optional<Cur> failed_open_;                 // last failed open (log once)
  std::vector<int32_t> wide_;
};
