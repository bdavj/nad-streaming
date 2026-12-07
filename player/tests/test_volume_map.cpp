#include <gtest/gtest.h>

#include "volume_map.h"

TEST(VolumeMap, Linear) {
  VolumeMap m;
  EXPECT_DOUBLE_EQ(m.to_db(0), -70);
  EXPECT_DOUBLE_EQ(m.to_db(100), -20);
  EXPECT_DOUBLE_EQ(m.to_db(50), -45);
  EXPECT_EQ(m.to_pct(-45.0), 50);
}
TEST(VolumeMap, RoundsToHalfDb) {
  VolumeMap m;
  EXPECT_DOUBLE_EQ(m.to_db(1), -69.5);   // -69.5 exactly
  EXPECT_DOUBLE_EQ(m.to_db(33), -53.5);  // -53.5
}
TEST(VolumeMap, ClampsOutsideRange) {
  VolumeMap m;
  EXPECT_EQ(m.to_pct(-10), 100);
  EXPECT_EQ(m.to_pct(-90), 0);
  EXPECT_DOUBLE_EQ(m.to_db(200), -20);
}
TEST(VolumeMap, CustomRange) {
  VolumeMap m{-60, -30};
  EXPECT_DOUBLE_EQ(m.to_db(100), -30);
  EXPECT_EQ(m.to_pct(-45), 50);
}
