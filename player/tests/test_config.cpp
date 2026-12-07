#include <gtest/gtest.h>

#include "config.h"

TEST(Config, ParsesAndDefaults) {
  auto c = parse_config("# c\nname=Living Room\nidle_off_min=5\nbogus=1\nallow_unpaired=0\n", "host");
  EXPECT_EQ(c.name, "Living Room"); EXPECT_EQ(c.idle_off_min, 5); EXPECT_FALSE(c.allow_unpaired);
  EXPECT_EQ(parse_config("", "host").name, "host");
}
TEST(Config, ParsesRemainingKeys) {
  auto c = parse_config("min_db=-60\nmax_db=-30.5\ndelay_us=-1500\nformats=pcm\n", "h");
  EXPECT_DOUBLE_EQ(c.min_db, -60); EXPECT_DOUBLE_EQ(c.max_db, -30.5);
  EXPECT_EQ(c.delay_us, -1500); EXPECT_EQ(c.formats, "pcm");
  EXPECT_TRUE(c.allow_unpaired);
}
TEST(Config, BadValuesKeepDefaultsAndTrimsWhitespace) {
  auto c = parse_config("  idle_off_min = abc \r\nname = X \r\n", "h");
  EXPECT_EQ(c.idle_off_min, 10);
  EXPECT_EQ(c.name, "X");
}
