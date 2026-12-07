#pragma once
#include <chrono>
#include <cstdint>
#include <optional>

#include "amp_protocol.h"
#include "display.h"
#include "ports.h"
#include "volume_map.h"

using Clock = std::chrono::steady_clock;

// Glue between the Sendspin client and the amp. Main-loop thread only; no locking.
class Policy {
 public:
  Policy(AmpPort& amp, ClientPort& client, Display& display, VolumeMap vm,
         std::chrono::minutes idle_off);
  void on_stream_start(Clock::time_point now);  // idempotent while streaming (format updates)
  void on_stream_end(Clock::time_point now);
  void on_ma_volume(uint8_t pct);
  void on_ma_muted(bool muted);
  void on_amp_message(const AmpMessage& m, Clock::time_point now);
  void tick(Clock::time_point now);  // call >= 1 Hz from main loop
  bool streaming() const { return streaming_; }

 private:
  bool on_sendspin_source() const;
  void select_source(Clock::time_point now);
  void leave_stream();

  AmpPort& amp_;
  ClientPort& client_;
  Display& display_;
  VolumeMap vm_;
  std::chrono::minutes idle_off_;

  bool streaming_ = false;
  std::optional<Clock::time_point> pending_select_deadline_;
  std::optional<Clock::time_point> select_guard_deadline_;  // Source=9 sent, awaiting echo
  std::optional<Clock::time_point> idle_deadline_;
  std::optional<Clock::time_point> next_poll_;  // amp state is polled while the amp is on
  std::optional<uint8_t> last_pct_;
  std::optional<bool> last_muted_;
};
