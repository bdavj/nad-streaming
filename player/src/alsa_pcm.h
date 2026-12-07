#pragma once
#include <string>

#include "pcm_device.h"

typedef struct _snd_pcm snd_pcm_t;

// ALSA playback device, interleaved stereo, ~150 ms buffer in 4 periods.
class AlsaPcm : public PcmDevice {
 public:
  explicit AlsaPcm(std::string dev = "hw:0,0");
  ~AlsaPcm() override;
  AlsaPcm(const AlsaPcm&) = delete;
  AlsaPcm& operator=(const AlsaPcm&) = delete;
  bool open(uint32_t rate, PcmFormat fmt) override;
  void close() override;
  void drain() override;
  bool is_open() const override { return pcm_ != nullptr; }
  long write(const void* frames, size_t n, int timeout_ms) override;
  long delay_frames() override;
  bool recover(long err) override;

 private:
  std::string dev_;
  snd_pcm_t* pcm_ = nullptr;
};
