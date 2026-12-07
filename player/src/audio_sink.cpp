#include "audio_sink.h"

#include <cerrno>
#include <cstdio>

#include "sample_convert.h"

#ifndef ESTRPIPE
#define ESTRPIPE 86  // Linux value; absent on macOS
#endif

AudioSink::AudioSink(PcmDevice& dev, std::function<int64_t()> now_us,
                     std::function<void(uint32_t, int64_t)> notify)
    : dev_(dev), now_us_(std::move(now_us)), notify_(std::move(notify)) {}

void AudioSink::report(uint32_t frames) {
  if (frames == 0 || !notify_) return;
  notify_(frames, now_us_());
}

size_t AudioSink::write(std::span<const uint8_t> pcm, const sendspin::AudioFormat& fmt,
                        uint32_t timeout_ms) {
  std::lock_guard<std::mutex> lk(mu_);
  const bool ok_depth = fmt.bits_per_sample == 16 || fmt.bits_per_sample == 24;
  if (!ok_depth || fmt.channels != 2 || fmt.sample_rate == 0) {
    if (!bad_fmt_ || !(*bad_fmt_ == fmt)) {
      std::fprintf(stderr, "audio: unsupported format %u Hz, %u ch, %u bit; dropping\n",
                   fmt.sample_rate, fmt.channels, fmt.bits_per_sample);
      bad_fmt_ = fmt;
    }
    return pcm.size();
  }
  const size_t in_frame = size_t(fmt.channels) * (fmt.bits_per_sample / 8);
  const size_t total_frames = pcm.size() / in_frame;
  const size_t usable = total_frames * in_frame;
  if (total_frames == 0) return pcm.size();

  const Cur want{fmt.sample_rate, fmt.bits_per_sample == 16 ? PcmFormat::S16_LE : PcmFormat::S24_LE};
  if (!cur_ || !(*cur_ == want) || !dev_.is_open()) {
    if (cur_ && dev_.is_open()) {
      dev_.drain();
      dev_.close();
    }
    cur_.reset();
    if (!dev_.open(want.rate, want.fmt)) {
      if (!failed_open_ || !(*failed_open_ == want)) {
        std::fprintf(stderr, "audio: cannot open device at %u Hz; dropping\n", want.rate);
        failed_open_ = want;
      }
      report(uint32_t(total_frames));
      return pcm.size();
    }
    failed_open_.reset();
    cur_ = want;
  }

  const void* base;
  size_t out_frame;
  if (fmt.bits_per_sample == 24) {
    s24_packed_to_s24le32(pcm.first(usable), wide_);
    base = wide_.data();
    out_frame = 8;
  } else {
    base = pcm.data();
    out_frame = 4;
  }

  const int64_t deadline = now_us_() + int64_t(timeout_ms) * 1000;
  size_t done = 0;
  bool dropped_rest = false;
  while (done < total_frames) {
    int64_t left_us = deadline - now_us_();
    int to_ms = left_us > 0 ? int((left_us + 999) / 1000) : 0;
    long r = dev_.write(static_cast<const uint8_t*>(base) + done * out_frame, total_frames - done,
                        to_ms);
    if (r > 0) {
      done += size_t(r);
    } else if (r == 0 || r == -EAGAIN) {
      if (timeout_ms == 0 || now_us_() >= deadline) break;
    } else if (r == -EPIPE || r == -ESTRPIPE) {
      if (!dev_.recover(r)) {
        std::fprintf(stderr, "audio: underrun recovery failed; closing device\n");
        dev_.close();
        cur_.reset();
        dropped_rest = true;
        break;
      }
    } else {
      std::fprintf(stderr, "audio: write error %ld; closing device\n", r);
      dev_.close();
      cur_.reset();
      dropped_rest = true;
      break;
    }
  }

  if (dropped_rest) {
    report(uint32_t(total_frames));  // dropped frames count as played
    return pcm.size();
  }
  if (done > 0) {
    long d = dev_.delay_frames();
    if (d < 0) d = 0;
    int64_t finish = now_us_() + int64_t(d) * 1'000'000 / int64_t(fmt.sample_rate);
    if (notify_) notify_(uint32_t(done), finish);
  }
  size_t consumed = done * in_frame;
  // Trailing partial-frame bytes (shouldn't occur) are dropped with a full write.
  if (done == total_frames) consumed = pcm.size();
  return consumed;
}

void AudioSink::stop() {
  std::lock_guard<std::mutex> lk(mu_);
  if (dev_.is_open()) dev_.close();
  cur_.reset();
}
