#include <gtest/gtest.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

#include "wav_pcm.h"

using namespace std::chrono;

namespace {
std::string tmp_path() {
  char buf[] = "/tmp/wavpcm_XXXXXX";
  int fd = mkstemp(buf);
  close(fd);
  return buf;
}
}  // namespace

TEST(WavPcm, FastModeNeverBlocks) {
  auto path = tmp_path();
  WavPcm w(path);
  ASSERT_TRUE(w.open(48000, PcmFormat::S16_LE));
  std::vector<int16_t> pcm(48000 * 2);
  auto t0 = steady_clock::now();
  EXPECT_EQ(w.write(pcm.data(), 48000, 1000), 48000);
  EXPECT_LT(steady_clock::now() - t0, milliseconds(200));
  EXPECT_EQ(w.delay_frames(), 0);
  w.close();
  std::remove(path.c_str());
}

TEST(WavPcm, RealtimePacesLikeADac) {
  auto path = tmp_path();
  WavPcm w(path, /*realtime=*/true, /*buffer_ms=*/50);
  ASSERT_TRUE(w.open(48000, PcmFormat::S16_LE));
  std::vector<int16_t> pcm(48000 * 2);
  auto t0 = steady_clock::now();
  long done = 0;
  while (done < 4800) done += w.write(pcm.data(), size_t(4800 - done), 1000);  // 100 ms of audio
  auto took = steady_clock::now() - t0;
  EXPECT_GE(took, milliseconds(40));  // 50 ms buffered, the rest at playback speed
  EXPECT_LT(took, milliseconds(400));
  long d = w.delay_frames();
  EXPECT_GT(d, 0);
  EXPECT_LE(d, 2400);
  w.close();
  std::remove(path.c_str());
}

TEST(WavPcm, RealtimeWriteBoundedByTimeout) {
  auto path = tmp_path();
  WavPcm w(path, true, 50);
  ASSERT_TRUE(w.open(48000, PcmFormat::S16_LE));
  std::vector<int16_t> pcm(48000 * 2);
  auto t0 = steady_clock::now();
  long n = w.write(pcm.data(), 48000, 20);
  EXPECT_LT(steady_clock::now() - t0, milliseconds(200));
  EXPECT_GE(n, 0);
  EXPECT_LT(n, 48000);
  w.close();
  std::remove(path.c_str());
}
