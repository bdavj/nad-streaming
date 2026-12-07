#include "alsa_pcm.h"

#include <alsa/asoundlib.h>

#include <cerrno>
#include <cstdio>

AlsaPcm::AlsaPcm(std::string dev) : dev_(std::move(dev)) {}
AlsaPcm::~AlsaPcm() { close(); }

bool AlsaPcm::open(uint32_t rate, PcmFormat fmt) {
  close();
  snd_pcm_t* h = nullptr;
  int err = snd_pcm_open(&h, dev_.c_str(), SND_PCM_STREAM_PLAYBACK, 0);
  if (err < 0) {
    std::fprintf(stderr, "alsa: open %s: %s\n", dev_.c_str(), snd_strerror(err));
    return false;
  }
  // soft_resample = 0: the hardware runs at the stream's native rate; never resample.
  err = snd_pcm_set_params(h, fmt == PcmFormat::S16_LE ? SND_PCM_FORMAT_S16_LE : SND_PCM_FORMAT_S24_LE,
                           SND_PCM_ACCESS_RW_INTERLEAVED, 2, rate, 0, 150000);
  if (err < 0) {
    std::fprintf(stderr, "alsa: set_params %u Hz: %s\n", rate, snd_strerror(err));
    snd_pcm_close(h);
    return false;
  }
  snd_pcm_uframes_t buf = 0, per = 0;
  if (snd_pcm_get_params(h, &buf, &per) == 0) {
    // set_params starts the device only when ~the whole buffer is queued; until then
    // snd_pcm_delay reports queued frames that are not yet playing. Start after one period
    // so the reported delay is truthful.
    snd_pcm_sw_params_t* sw;
    snd_pcm_sw_params_alloca(&sw);
    if (snd_pcm_sw_params_current(h, sw) < 0 ||
        snd_pcm_sw_params_set_start_threshold(h, sw, per) < 0 || snd_pcm_sw_params(h, sw) < 0)
      std::fprintf(stderr, "alsa: could not set start threshold\n");
    std::fprintf(stderr, "alsa: %u Hz buffer %lu period %lu frames\n", rate, (unsigned long)buf,
                 (unsigned long)per);
  }
  pcm_ = h;
  return true;
}

void AlsaPcm::close() {
  if (!pcm_) return;
  snd_pcm_drop(pcm_);
  snd_pcm_close(pcm_);
  pcm_ = nullptr;
}

void AlsaPcm::drain() {
  if (pcm_) snd_pcm_drain(pcm_);
}

long AlsaPcm::write(const void* frames, size_t n, int timeout_ms) {
  if (!pcm_) return -EBADF;
  // Wait for room first so a stalled device cannot block past the caller's budget.
  int w = snd_pcm_wait(pcm_, timeout_ms);
  if (w < 0) return w;
  if (w == 0) return 0;
  snd_pcm_sframes_t r = snd_pcm_writei(pcm_, frames, n);
  if (r == -EAGAIN) return 0;
  return r;
}

long AlsaPcm::delay_frames() {
  if (!pcm_) return 0;
  snd_pcm_sframes_t d = 0;
  if (snd_pcm_delay(pcm_, &d) < 0 || d < 0) return 0;
  return d;
}

bool AlsaPcm::recover(long err) {
  if (!pcm_) return false;
  return snd_pcm_recover(pcm_, int(err), 1) == 0;
}
