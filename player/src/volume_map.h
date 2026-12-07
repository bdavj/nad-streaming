#pragma once
#include <cstdint>

struct VolumeMap {
  double min_db{-70}, max_db{-20};
  double to_db(uint8_t pct) const;  // linear, rounded to 0.5 dB
  uint8_t to_pct(double db) const;  // inverse, rounded, clamped 0..100
};
