#include "policy.h"

#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
constexpr int kSendspinSource = 9;
constexpr auto kSelectDelay = std::chrono::seconds(5);
constexpr auto kSelectGuard = std::chrono::seconds(3);
// The amp only reports to the card while the card's input is selected, so a switch to another
// input (or power-off from there) goes unannounced. Ask instead.
constexpr auto kPollInterval = std::chrono::seconds(2);
}  // namespace

Policy::Policy(AmpPort& amp, ClientPort& client, Display& display, VolumeMap vm,
               std::chrono::minutes idle_off)
    : amp_(amp), client_(client), display_(display), vm_(vm), idle_off_(idle_off) {}

bool Policy::on_sendspin_source() const {
  auto s = amp_.state();
  return s.source && *s.source == kSendspinSource;
}

void Policy::select_source(Clock::time_point now) {
  amp_.send("Main.Source", "9");
  select_guard_deadline_ = now + kSelectGuard;
}

void Policy::leave_stream() {
  streaming_ = false;  // at most one leave per stream; next start is a fresh start
  pending_select_deadline_.reset();
  select_guard_deadline_.reset();
  client_.leave();
}

void Policy::on_stream_start(Clock::time_point now) {
  if (streaming_) return;  // format update
  streaming_ = true;
  idle_deadline_.reset();
  auto s = amp_.state();
  if (!(s.power && *s.power)) {
    amp_.send("Main.Power", "On");
    pending_select_deadline_ = now + kSelectDelay;
  } else if (!(s.source && *s.source == kSendspinSource)) {
    select_source(now);
  }
  display_.set_enabled(true);
  display_.set_playing(true);
}

void Policy::on_stream_end(Clock::time_point now) {
  streaming_ = false;
  display_.set_playing(false);
  idle_deadline_ = now + idle_off_;
}

void Policy::on_ma_volume(uint8_t pct) {
  if (!on_sendspin_source()) return;
  char buf[32];
  std::snprintf(buf, sizeof buf, "%.1f", vm_.to_db(pct));
  amp_.send("Main.Volume", buf);
  last_pct_ = pct;
}

void Policy::on_ma_muted(bool muted) {
  if (!on_sendspin_source()) return;
  amp_.send("Main.Mute", muted ? "On" : "Off");
  last_muted_ = muted;
}

void Policy::on_amp_message(const AmpMessage& m, Clock::time_point now) {
  if (m.key == "Main.Power" || m.key == "Main.Source") {
    auto s = amp_.state();
    bool power = s.power.value_or(false);
    int source = s.source.value_or(-1);
    if (m.key == "Main.Power") {
      power = m.value == "On";
      if (power && pending_select_deadline_) {
        pending_select_deadline_.reset();
        select_source(now);
      }
    } else {
      source = std::atoi(m.value.c_str());
    }
    bool on9 = power && source == kSendspinSource;
    display_.set_enabled(on9);
    if (m.key == "Main.Source" && source == kSendspinSource) select_guard_deadline_.reset();
    // While powering on / selecting, the amp's announcements of its old state are not the
    // user's doing; the guard ends on Source=9 or a short timeout (see tick).
    bool guarded = pending_select_deadline_ || select_guard_deadline_;
    if (!on9 && streaming_ && !guarded) leave_stream();
  } else if (m.key == "Main.Volume") {
    char* end = nullptr;
    double db = std::strtod(m.value.c_str(), &end);
    if (end == m.value.c_str()) return;
    uint8_t pct = vm_.to_pct(db);
    if (!last_pct_ || *last_pct_ != pct) {
      last_pct_ = pct;
      client_.report_volume(pct);
    }
  } else if (m.key == "Main.Mute") {
    bool muted = m.value == "On";
    if (!last_muted_ || *last_muted_ != muted) {
      last_muted_ = muted;
      client_.report_muted(muted);
    }
  } else if (m.key == "Media.Action") {
    auto s = amp_.state();
    if (!(s.power && *s.power) || !on_sendspin_source()) return;
    // parse_media_action has no PlayPause (not a documented NAD action); tolerate it anyway.
    auto a = m.value == "PlayPause" ? std::optional<MediaAction>(MediaAction::PlayPause)
                                    : parse_media_action(m.value);
    if (!a) return;
    if (*a == MediaAction::PlayPause) a = streaming_ ? MediaAction::Pause : MediaAction::Play;
    client_.send_command(*a);
  }
}

void Policy::tick(Clock::time_point now) {
  if (amp_.state().power.value_or(false) && (!next_poll_ || now >= *next_poll_)) {
    amp_.query("Main.Power");
    amp_.query("Main.Source");
    next_poll_ = now + kPollInterval;
  }
  if (pending_select_deadline_ && now >= *pending_select_deadline_) {
    pending_select_deadline_.reset();
    select_source(now);
  }
  if (select_guard_deadline_ && now >= *select_guard_deadline_) {
    select_guard_deadline_.reset();
    auto s = amp_.state();
    bool off = s.power && !*s.power;
    bool other = s.source && *s.source != kSendspinSource;
    if (streaming_ && (off || other)) leave_stream();
  }
  if (idle_deadline_ && now >= *idle_deadline_) {
    idle_deadline_.reset();
    auto s = amp_.state();
    if (s.power && *s.power && on_sendspin_source()) amp_.send("Main.Power", "Off");
  }
}
