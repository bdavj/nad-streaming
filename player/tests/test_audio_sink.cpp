#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cerrno>
#include <thread>
#include <algorithm>
#include <string>
#include <vector>

#include "audio_sink.h"

namespace {
struct FakePcm : PcmDevice {
  std::vector<std::string> calls;
  bool opened = false;
  std::atomic<bool> in_write{false};
  std::atomic<int> overlaps{0};
  long delay = 0;
  int epipe_on_write = -1;  // 1-based write index that fails once with -EPIPE
  int writes = 0;
  bool threaded = false;
  size_t frames_written = 0;
  size_t max_per_write = SIZE_MAX;
  std::vector<int32_t> last24;
  bool open(uint32_t r, PcmFormat f) override {
    calls.push_back("open" + std::to_string(r) + (f == PcmFormat::S16_LE ? "/16" : "/24"));
    opened = true;
    return true;
  }
  void close() override {
    if (in_write) ++overlaps;
    calls.push_back("close");
    opened = false;
  }
  void drain() override { calls.push_back("drain"); }
  bool is_open() const override { return opened; }
  long write(const void* p, size_t n, int) override {
    ++writes;
    in_write = true;
    struct Guard { std::atomic<bool>& b; ~Guard() { b = false; } } g{in_write};
    if (threaded) std::this_thread::sleep_for(std::chrono::microseconds(50));
    if (writes == epipe_on_write) { calls.push_back("epipe"); return -EPIPE; }
    size_t k = std::min(n, max_per_write);
    frames_written += k;
    calls.push_back("write");
    last24.assign(static_cast<const int32_t*>(p), static_cast<const int32_t*>(p) + k * 2);
    return long(k);
  }
  long delay_frames() override { return delay; }
  bool recover(long) override { calls.push_back("recover"); return true; }
  int count(const std::string& p) const {
    int c = 0;
    for (auto& s : calls) if (s.rfind(p, 0) == 0) ++c;
    return c;
  }
};

struct Rec { uint32_t frames; int64_t finish; };

struct Fx {
  FakePcm dev;
  int64_t now = 1'000'000;
  std::vector<Rec> notes;
  AudioSink sink{dev, [this] { return now; },
                 [this](uint32_t f, int64_t t) { notes.push_back({f, t}); }};
};
}  // namespace

TEST(AudioSink, OpensWithFormat) {
  Fx f;
  std::vector<uint8_t> pcm(441 * 4);
  EXPECT_EQ(f.sink.write(pcm, {44100, 2, 16}, 100), pcm.size());
  EXPECT_EQ(f.dev.count("open"), 1);
  EXPECT_EQ(f.dev.calls.front(), "open44100/16");
}

TEST(AudioSink, ReopensOnceOnFormatChange) {
  Fx f;
  std::vector<uint8_t> a(100 * 4), b(50 * 6);
  for (int i = 0; i < 3; ++i) f.sink.write(a, {44100, 2, 16}, 100);
  f.sink.write(b, {96000, 2, 24}, 100);
  f.sink.write(b, {96000, 2, 24}, 100);
  EXPECT_EQ(f.dev.count("open"), 2);
  EXPECT_EQ(f.dev.frames_written, 3u * 100 + 2u * 50);
  auto& c = f.dev.calls;
  auto o2 = std::find(c.begin(), c.end(), "open96000/24");
  ASSERT_NE(o2, c.end());
  EXPECT_NE(std::find(c.begin(), o2, "drain"), o2);
}

TEST(AudioSink, NotifiesFinishTime) {
  Fx f;
  f.dev.delay = 4410;
  std::vector<uint8_t> pcm(441 * 4);
  f.sink.write(pcm, {44100, 2, 16}, 100);
  ASSERT_EQ(f.notes.size(), 1u);
  EXPECT_EQ(f.notes[0].frames, 441u);
  EXPECT_EQ(f.notes[0].finish, 1'100'000);
}

TEST(AudioSink, RecoversFromUnderrun) {
  Fx f;
  f.dev.epipe_on_write = 2;
  std::vector<uint8_t> pcm(100 * 4);
  f.sink.write(pcm, {44100, 2, 16}, 100);
  EXPECT_EQ(f.sink.write(pcm, {44100, 2, 16}, 100), pcm.size());
  EXPECT_EQ(f.dev.count("recover"), 1);
  EXPECT_EQ(f.dev.writes, 3);
  EXPECT_EQ(f.dev.frames_written, 200u);
}

TEST(AudioSink, RejectsUnsupportedDepth) {
  Fx f;
  std::vector<uint8_t> pcm(100 * 8);
  testing::internal::CaptureStderr();
  EXPECT_EQ(f.sink.write(pcm, {44100, 2, 32}, 100), pcm.size());
  EXPECT_EQ(f.sink.write(pcm, {44100, 2, 32}, 100), pcm.size());
  std::string err = testing::internal::GetCapturedStderr();
  EXPECT_TRUE(f.dev.calls.empty());
  size_t first = err.find("unsupported");
  ASSERT_NE(first, std::string::npos);
  EXPECT_EQ(err.find("unsupported", first + 1), std::string::npos);
}

TEST(AudioSink, ConvertsPacked24) {
  Fx f;
  const uint8_t in[] = {0x01, 0x02, 0x03, 0xFF, 0xFF, 0xFF};
  EXPECT_EQ(f.sink.write(in, {48000, 2, 24}, 100), 6u);
  EXPECT_EQ(f.dev.calls.front(), "open48000/24");
  ASSERT_EQ(f.dev.last24.size(), 2u);
  EXPECT_EQ(f.dev.last24[0], 0x030201);
  EXPECT_EQ(f.dev.last24[1], -1);
}

TEST(AudioSink, PartialWriteLoopsUntilDone) {
  Fx f;
  f.dev.max_per_write = 30;
  std::vector<uint8_t> pcm(100 * 4);
  EXPECT_EQ(f.sink.write(pcm, {44100, 2, 16}, 100), pcm.size());
  EXPECT_EQ(f.dev.frames_written, 100u);
  ASSERT_EQ(f.notes.size(), 1u);
  EXPECT_EQ(f.notes[0].frames, 100u);
}

TEST(AudioSink, StopDropsAndCloses) {
  Fx f;
  std::vector<uint8_t> pcm(10 * 4);
  f.sink.write(pcm, {44100, 2, 16}, 100);
  f.sink.stop();
  EXPECT_EQ(f.dev.count("drain"), 0);
  EXPECT_EQ(f.dev.calls.back(), "close");
}

TEST(AudioSink, StopFromOtherThreadNeverOverlapsWrite) {
  Fx f;
  f.dev.threaded = true;
  std::atomic<bool> done{false};
  std::thread w([&] {
    std::vector<uint8_t> pcm(10 * 4);
    for (int i = 0; i < 300; ++i) f.sink.write(pcm, {44100, 2, 16}, 100);
    done = true;
  });
  while (!done) {
    f.sink.stop();
    std::this_thread::sleep_for(std::chrono::microseconds(30));
  }
  w.join();
  f.sink.stop();
  EXPECT_EQ(f.dev.overlaps, 0);
  EXPECT_FALSE(f.dev.opened);
}
