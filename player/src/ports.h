#pragma once
#include <cstdint>
#include <optional>
#include <string_view>

enum class MediaAction { Play, Pause, PlayPause, Next, Previous, Stop };

struct AmpState {
  std::optional<bool> power;
  std::optional<int> source;
  std::optional<double> volume_db;
  std::optional<bool> muted;
};

// Implemented by AmpLink and test fakes.
struct AmpPort {
  virtual ~AmpPort() = default;
  virtual void send(std::string_view key, std::string_view value) = 0;
  virtual void query(std::string_view key) = 0;
  virtual AmpState state() const = 0;
};

// Implemented in app.cpp and test fakes.
struct ClientPort {
  virtual ~ClientPort() = default;
  virtual void leave() = 0;
  virtual void report_volume(uint8_t pct) = 0;
  virtual void report_muted(bool muted) = 0;
  virtual bool send_command(MediaAction a) = 0;  // false if not supported by server
};
