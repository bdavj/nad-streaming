#pragma once
#include <cstdint>
#include <string>
#include <string_view>

struct Config {
  std::string name;
  int idle_off_min{10};
  double min_db{-70}, max_db{-20};
  bool allow_unpaired{true};
  int32_t delay_us{0};
  std::string formats{"all"};
  std::string log_level{"warn"};  // debug|info|warn|error (any case); unknown values keep "warn"
};

// key=value lines; '#' comments; unknown keys and unparsable values are ignored.
// Validation (with a warning on stderr): min_db/max_db must be finite with min_db < max_db,
// else both revert to defaults; idle_off_min must be >= 1; allow_unpaired takes
// 1/true/yes/on or 0/false/no/off (any case), anything else keeps the default.
Config parse_config(std::string_view text, std::string default_name);
