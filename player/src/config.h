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
};

// key=value lines; '#' comments; unknown keys and unparsable values are ignored.
Config parse_config(std::string_view text, std::string default_name);
