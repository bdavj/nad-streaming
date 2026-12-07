#pragma once
#include <sendspin/config.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include "ports.h"

struct TrackInfo {
  std::string title, artist, album;
  std::optional<uint32_t> duration_ms;  // nullopt or 0 = unknown
};

// e.g. "FLAC 24/96", "PCM 16/44.1"
std::string quality_text(sendspin::SendspinCodecFormat codec, uint32_t rate, uint8_t bits);

// Pushes track info to the amp front display (UI.* keys). Sends nothing while disabled
// (amp not on the Sendspin source); enabling resends everything current.
class Display {
 public:
  explicit Display(AmpPort& amp, size_t max_field_bytes = 64);
  void set_enabled(bool on);
  void set_track(const TrackInfo& t);
  void set_playing(bool playing);
  void set_progress_ms(uint32_t ms);
  void set_quality(std::string text);
  void clear();
  void refresh();

 private:
  struct Field {
    std::optional<std::string> cur, sent;  // current value; value last sent to the amp
  };
  void set(Field& f, const char* key, std::string v);
  void send_field(Field& f, const char* key);

  AmpPort& amp_;
  size_t max_;
  bool enabled_ = true;
  Field title_, artist_, album_, total_, state_, time_, quality_;
};
