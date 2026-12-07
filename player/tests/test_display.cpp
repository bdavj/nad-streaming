#include <gtest/gtest.h>

#include <string>
#include <utility>
#include <vector>

#include "display.h"

namespace {
struct FakeAmp : AmpPort {
  std::vector<std::pair<std::string, std::string>> sent;
  void send(std::string_view k, std::string_view v) override { sent.emplace_back(k, v); }
  void query(std::string_view) override {}
  AmpState state() const override { return {}; }
  bool has(const std::string& k, const std::string& v) const {
    for (auto& p : sent)
      if (p.first == k && p.second == v) return true;
    return false;
  }
  int count(const std::string& k) const {
    int n = 0;
    for (auto& p : sent) n += p.first == k;
    return n;
  }
};
}  // namespace

TEST(Display, SendsTrack) {
  FakeAmp amp;
  Display d(amp);
  d.set_track({"T", "A", "Al", 184500});
  EXPECT_TRUE(amp.has("UI.Title", "T"));
  EXPECT_TRUE(amp.has("UI.Artist", "A"));
  EXPECT_TRUE(amp.has("UI.Album", "Al"));
  EXPECT_TRUE(amp.has("UI.TotalTime", "184"));
}

TEST(Display, UnknownDurationIsMinusOne) {
  FakeAmp amp;
  Display d(amp);
  d.set_track({"T", "A", "Al", std::nullopt});
  EXPECT_TRUE(amp.has("UI.TotalTime", "-1"));
}

TEST(Display, ZeroDurationIsUnknown) {
  FakeAmp amp;
  Display d(amp);
  d.set_track({"T", "A", "Al", 0});  // live stream / unknown: the library reports 0
  EXPECT_TRUE(amp.has("UI.TotalTime", "-1"));
  EXPECT_FALSE(amp.has("UI.TotalTime", "0"));
}

TEST(Display, UnchangedFieldsNotResent) {
  FakeAmp amp;
  Display d(amp);
  d.set_track({"T", "A", "Al", 1000});
  amp.sent.clear();
  d.set_track({"T", "A2", "Al", 1000});
  ASSERT_EQ(amp.sent.size(), 1u);
  EXPECT_TRUE(amp.has("UI.Artist", "A2"));
  amp.sent.clear();
  d.refresh();
  EXPECT_TRUE(amp.has("UI.Title", "T"));
  EXPECT_TRUE(amp.has("UI.Artist", "A2"));
}

TEST(Display, PlayState) {
  FakeAmp amp;
  Display d(amp);
  d.set_playing(true);
  d.set_playing(false);
  ASSERT_EQ(amp.sent.size(), 2u);
  EXPECT_TRUE(amp.has("UI.PlayState", "Play"));
  EXPECT_TRUE(amp.has("UI.PlayState", "Pause"));
}

TEST(Display, ProgressOncePerSecond) {
  FakeAmp amp;
  Display d(amp);
  d.set_progress_ms(1000);
  d.set_progress_ms(1500);
  d.set_progress_ms(2000);
  ASSERT_EQ(amp.sent.size(), 2u);
  EXPECT_TRUE(amp.has("UI.PlayTime", "1"));
  EXPECT_TRUE(amp.has("UI.PlayTime", "2"));
}

TEST(Display, DisabledSendsNothingThenRefreshes) {
  FakeAmp amp;
  Display d(amp);
  d.set_enabled(false);
  d.set_track({"T", "A", "Al", 184500});
  d.set_progress_ms(3000);
  EXPECT_TRUE(amp.sent.empty());
  d.set_enabled(true);
  EXPECT_TRUE(amp.has("UI.Title", "T"));
  EXPECT_TRUE(amp.has("UI.Artist", "A"));
  EXPECT_TRUE(amp.has("UI.Album", "Al"));
  EXPECT_TRUE(amp.has("UI.TotalTime", "184"));
  EXPECT_TRUE(amp.has("UI.PlayTime", "3"));
}

TEST(Display, SanitizesAndTruncates) {
  FakeAmp amp;
  Display d(amp);
  d.set_track({std::string(100, 'a') + "\r", "", "", 1000});
  EXPECT_TRUE(amp.has("UI.Title", std::string(64, 'a')));
}

TEST(Display, QualityAndClear) {
  FakeAmp amp;
  Display d(amp);
  d.set_quality("FLAC 24/96");
  EXPECT_TRUE(amp.has("UI.Quality", "FLAC 24/96"));
  d.set_track({"T", "A", "Al", 5000});
  d.set_progress_ms(4000);
  amp.sent.clear();
  d.clear();
  EXPECT_TRUE(amp.has("UI.Title", ""));
  EXPECT_TRUE(amp.has("UI.Artist", ""));
  EXPECT_TRUE(amp.has("UI.Album", ""));
  EXPECT_TRUE(amp.has("UI.TotalTime", "-1"));
  EXPECT_TRUE(amp.has("UI.PlayTime", "0"));
}

TEST(Display, QualityText) {
  using sendspin::SendspinCodecFormat;
  EXPECT_EQ(quality_text(SendspinCodecFormat::FLAC, 96000, 24), "FLAC 24/96");
  EXPECT_EQ(quality_text(SendspinCodecFormat::PCM, 44100, 16), "PCM 16/44.1");
  EXPECT_EQ(quality_text(SendspinCodecFormat::FLAC, 192000, 24), "FLAC 24/192");
  EXPECT_EQ(quality_text(SendspinCodecFormat::FLAC, 176400, 24), "FLAC 24/176.4");
  EXPECT_EQ(quality_text(SendspinCodecFormat::FLAC, 88200, 24), "FLAC 24/88.2");
  EXPECT_EQ(quality_text(SendspinCodecFormat::OPUS, 48000, 16), "OPUS 16/48");
  EXPECT_EQ(quality_text(SendspinCodecFormat::UNSUPPORTED, 48000, 16), "? 16/48");
}
