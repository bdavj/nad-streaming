#include <gtest/gtest.h>

#include <string>
#include <utility>
#include <vector>

#include "policy.h"

using namespace std::chrono_literals;

namespace {
using Sends = std::vector<std::pair<std::string, std::string>>;

struct FakeAmp : AmpPort {
  Sends sent;
  AmpState st;
  void send(std::string_view k, std::string_view v) override { sent.emplace_back(k, v); }
  std::vector<std::string> queries;
  void query(std::string_view k) override { queries.emplace_back(k); }
  AmpState state() const override { return st; }
};

struct FakeClient : ClientPort {
  int leaves = 0;
  std::vector<uint8_t> vols;
  std::vector<bool> mutes;
  std::vector<MediaAction> cmds;
  void leave() override { ++leaves; }
  void report_volume(uint8_t p) override { vols.push_back(p); }
  void report_muted(bool m) override { mutes.push_back(m); }
  bool send_command(MediaAction a) override {
    cmds.push_back(a);
    return true;
  }
};

struct PolicyTest : ::testing::Test {
  FakeAmp amp, display_amp;
  FakeClient client;
  Display display{display_amp};
  Policy policy{amp, client, display, VolumeMap{-70, -20}, 10min};
  Clock::time_point t0 = Clock::time_point{} + 1h;

  void set(bool power, int source) {
    amp.st.power = power;
    amp.st.source = source;
  }
  // Deliver a message as the amp link would: state first, then the message.
  void msg(const char* k, const char* v, Clock::time_point t) {
    std::string key = k, val = v;
    if (key == "Main.Power") amp.st.power = val == "On";
    if (key == "Main.Source") amp.st.source = std::stoi(val);
    policy.on_amp_message({key, val}, t);
  }
  static Sends S(std::initializer_list<std::pair<std::string, std::string>> l) { return l; }
};
}  // namespace

TEST_F(PolicyTest, PowersOnAndSelects) {
  set(false, 2);
  policy.on_stream_start(t0);
  EXPECT_EQ(amp.sent, S({{"Main.Power", "On"}}));
  msg("Main.Power", "On", t0 + 3s);
  policy.tick(t0 + 3s);
  EXPECT_EQ(amp.sent, S({{"Main.Power", "On"}, {"Main.Source", "9"}}));
  policy.tick(t0 + 6s);
  EXPECT_EQ(amp.sent.size(), 2u);
}

TEST_F(PolicyTest, SelectsSourceAfterPowerReport) {
  set(false, 2);
  policy.on_stream_start(t0);
  policy.tick(t0 + 1s);
  EXPECT_EQ(amp.sent.size(), 1u);
  msg("Main.Power", "On", t0 + 2s);
  policy.tick(t0 + 2s);
  EXPECT_EQ(amp.sent.back(), (std::pair<std::string, std::string>{"Main.Source", "9"}));
}

TEST_F(PolicyTest, SelectsSourceAfterDeadline) {
  set(false, 2);
  policy.on_stream_start(t0);
  policy.tick(t0 + 4s);
  EXPECT_EQ(amp.sent.size(), 1u);
  policy.tick(t0 + 5s);
  EXPECT_EQ(amp.sent, S({{"Main.Power", "On"}, {"Main.Source", "9"}}));
  policy.tick(t0 + 10s);
  msg("Main.Power", "On", t0 + 11s);
  EXPECT_EQ(amp.sent.size(), 2u);
}

TEST_F(PolicyTest, SelectsImmediatelyWhenOnOtherSource) {
  set(true, 2);
  policy.on_stream_start(t0);
  EXPECT_EQ(amp.sent, S({{"Main.Source", "9"}}));
}

TEST_F(PolicyTest, NothingWhenAlreadyOnSource9) {
  set(true, 9);
  policy.on_stream_start(t0);
  EXPECT_TRUE(amp.sent.empty());
}

TEST_F(PolicyTest, FormatUpdateNoResend) {
  set(true, 2);
  policy.on_stream_start(t0);
  policy.on_stream_start(t0 + 1s);
  EXPECT_EQ(amp.sent.size(), 1u);
  EXPECT_TRUE(policy.streaming());
}

TEST_F(PolicyTest, IdleOffAfterTimeout) {
  set(true, 9);
  policy.on_stream_start(t0);
  policy.on_stream_end(t0 + 1s);
  EXPECT_FALSE(policy.streaming());
  policy.tick(t0 + 1s + 9min);
  EXPECT_TRUE(amp.sent.empty());
  policy.tick(t0 + 1s + 10min);
  EXPECT_EQ(amp.sent, S({{"Main.Power", "Off"}}));
  policy.tick(t0 + 1s + 11min);
  EXPECT_EQ(amp.sent.size(), 1u);
}

TEST_F(PolicyTest, IdleOffSkipsOtherSource) {
  set(true, 9);
  policy.on_stream_start(t0);
  policy.on_stream_end(t0 + 1s);
  msg("Main.Source", "2", t0 + 2s);
  policy.tick(t0 + 20min);
  EXPECT_TRUE(amp.sent.empty());
}

TEST_F(PolicyTest, ResumeCancelsIdle) {
  set(true, 9);
  policy.on_stream_start(t0);
  policy.on_stream_end(t0 + 1s);
  policy.on_stream_start(t0 + 5min);
  policy.tick(t0 + 30min);
  EXPECT_TRUE(amp.sent.empty());
}

TEST_F(PolicyTest, LeavesOnSourceChange) {
  set(true, 9);
  policy.on_stream_start(t0);
  msg("Main.Source", "2", t0 + 1s);
  EXPECT_EQ(client.leaves, 1);
}

TEST_F(PolicyTest, LeavesOnPowerOff) {
  set(true, 9);
  policy.on_stream_start(t0);
  msg("Main.Power", "Off", t0 + 1s);
  EXPECT_EQ(client.leaves, 1);
}

TEST_F(PolicyTest, NoLeaveWhenStopped) {
  set(true, 9);
  msg("Main.Source", "2", t0);
  msg("Main.Power", "Off", t0);
  EXPECT_EQ(client.leaves, 0);
}

TEST_F(PolicyTest, DisplayDisabledWhenAmpOnOtherSourceAtStartup) {
  // Startup replies to Main.Power? / Main.Source? while the amp is on CD.
  msg("Main.Power", "On", t0);
  msg("Main.Source", "2", t0);
  display.set_track({"T", "A", "Al", 1000});
  display.set_playing(true);
  EXPECT_TRUE(display_amp.sent.empty());
  // Returning to source 9 re-enables and flushes.
  msg("Main.Source", "9", t0 + 1s);
  EXPECT_FALSE(display_amp.sent.empty());
}

TEST_F(PolicyTest, IgnoresMaVolumeOnOtherSource) {
  set(true, 2);
  policy.on_ma_volume(50);
  policy.on_ma_muted(true);
  EXPECT_TRUE(amp.sent.empty());
}

TEST_F(PolicyTest, SendsMaVolumeAndMuteOnSource9) {
  set(true, 9);
  policy.on_ma_volume(10);
  policy.on_ma_muted(true);
  EXPECT_EQ(amp.sent, S({{"Main.Volume", "-65.0"}, {"Main.Mute", "On"}}));
}

TEST_F(PolicyTest, NoVolumeEchoToMa) {
  set(true, 9);
  policy.on_ma_volume(50);  // -45.0 dB
  msg("Main.Volume", "-45.0", t0);
  EXPECT_TRUE(client.vols.empty());
}

TEST_F(PolicyTest, ReportsKnobChange) {
  set(true, 9);
  policy.on_ma_volume(50);
  msg("Main.Volume", "-30.0", t0);
  ASSERT_EQ(client.vols.size(), 1u);
  EXPECT_EQ(client.vols[0], 80);
  msg("Main.Volume", "-30.0", t0);
  EXPECT_EQ(client.vols.size(), 1u);
  msg("Main.Mute", "On", t0);
  msg("Main.Mute", "On", t0);
  ASSERT_EQ(client.mutes.size(), 1u);
  EXPECT_TRUE(client.mutes[0]);
}

TEST_F(PolicyTest, ForwardsRemoteOnSource9) {
  set(true, 9);
  msg("Media.Action", "SkipForward", t0);
  msg("Media.Action", "Stop", t0);
  msg("Media.Action", "PlayPause", t0);  // not streaming -> Play
  policy.on_stream_start(t0);
  msg("Media.Action", "PlayPause", t0);  // streaming -> Pause
  ASSERT_EQ(client.cmds.size(), 4u);
  EXPECT_EQ(client.cmds[0], MediaAction::Next);
  EXPECT_EQ(client.cmds[1], MediaAction::Stop);
  EXPECT_EQ(client.cmds[2], MediaAction::Play);
  EXPECT_EQ(client.cmds[3], MediaAction::Pause);
}

TEST_F(PolicyTest, IgnoresRemoteOnOtherSource) {
  set(true, 2);
  msg("Media.Action", "Play", t0);
  EXPECT_TRUE(client.cmds.empty());
}

TEST_F(PolicyTest, PowerUpAnnouncementDoesNotLeave) {
  set(false, 2);
  policy.on_stream_start(t0);
  msg("Main.Power", "On", t0 + 1s);
  msg("Main.Source", "2", t0 + 1s);  // amp's old input, before our select takes effect
  EXPECT_EQ(client.leaves, 0);
  EXPECT_EQ(amp.sent, S({{"Main.Power", "On"}, {"Main.Source", "9"}}));
  msg("Main.Source", "9", t0 + 2s);
  msg("Main.Source", "2", t0 + 3s);
  EXPECT_EQ(client.leaves, 1);
}

TEST_F(PolicyTest, AlreadyOnOtherSourceGuarded) {
  set(true, 2);
  policy.on_stream_start(t0);
  msg("Main.Source", "2", t0 + 1s);
  EXPECT_EQ(client.leaves, 0);
  msg("Main.Source", "9", t0 + 2s);
  msg("Main.Power", "Off", t0 + 3s);
  EXPECT_EQ(client.leaves, 1);
}

TEST_F(PolicyTest, GuardTimeoutLeavesIfStillOtherSource) {
  set(true, 2);
  policy.on_stream_start(t0);
  policy.tick(t0 + 2s);
  EXPECT_EQ(client.leaves, 0);
  policy.tick(t0 + 3s);
  EXPECT_EQ(client.leaves, 1);
}

TEST_F(PolicyTest, GuardTimeoutNoLeaveIfStateUnknown) {
  policy.on_stream_start(t0);  // power unknown -> power on path
  policy.tick(t0 + 5s);
  policy.tick(t0 + 9s);
  EXPECT_EQ(client.leaves, 0);
}

TEST_F(PolicyTest, LeaveCalledOncePerStream) {
  set(true, 9);
  policy.on_stream_start(t0);
  msg("Main.Source", "2", t0 + 1s);
  msg("Main.Source", "3", t0 + 2s);
  msg("Main.Power", "Off", t0 + 3s);
  EXPECT_EQ(client.leaves, 1);
}

TEST_F(PolicyTest, StreamStartAfterLeaveReselects) {
  set(true, 9);
  policy.on_stream_start(t0);
  msg("Main.Source", "2", t0 + 1s);
  EXPECT_EQ(client.leaves, 1);
  policy.on_stream_start(t0 + 10s);  // no on_stream_end happened
  EXPECT_EQ(amp.sent, S({{"Main.Source", "9"}}));
  EXPECT_TRUE(policy.streaming());
}

// The amp does not announce input changes made while another input is active, so the card
// must ask: every 2 s while the amp is on.
TEST_F(PolicyTest, PollsPowerAndSourceWhileOn) {
  set(true, 9);
  policy.tick(t0);
  EXPECT_EQ(amp.queries, (std::vector<std::string>{"Main.Power", "Main.Source"}));
  policy.tick(t0 + 1s);
  EXPECT_EQ(amp.queries.size(), 2u);
  policy.tick(t0 + 2s);
  EXPECT_EQ(amp.queries.size(), 4u);
}

TEST_F(PolicyTest, NoPollWhileOff) {
  set(false, 9);
  policy.tick(t0);
  policy.tick(t0 + 5s);
  EXPECT_TRUE(amp.queries.empty());
}

TEST_F(PolicyTest, PolledSourceChangeLeaves) {
  set(true, 9);
  policy.on_stream_start(t0);
  policy.tick(t0 + 1s);
  msg("Main.Source", "3", t0 + 1s);  // the amp's answer to the poll
  EXPECT_EQ(client.leaves, 1);
}
