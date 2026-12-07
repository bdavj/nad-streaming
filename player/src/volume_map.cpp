#include "volume_map.h"

#include <algorithm>
#include <cmath>

double VolumeMap::to_db(uint8_t pct) const {
  double p = std::min<double>(pct, 100.0);
  double db = min_db + (max_db - min_db) * p / 100.0;
  return std::round(db * 2.0) / 2.0;
}

uint8_t VolumeMap::to_pct(double db) const {
  if (max_db <= min_db) return 0;
  double p = std::round((db - min_db) / (max_db - min_db) * 100.0);
  return static_cast<uint8_t>(std::clamp(p, 0.0, 100.0));
}
