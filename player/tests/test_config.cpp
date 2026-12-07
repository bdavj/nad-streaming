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
TEST(Config, DbRangeMustBeFiniteAndOrdered) {
  auto c = parse_config("min_db=-20\nmax_db=-70\n", "h");  // reversed
  EXPECT_DOUBLE_EQ(c.min_db, -70); EXPECT_DOUBLE_EQ(c.max_db, -20);
  c = parse_config("min_db=-30\nmax_db=-30\n", "h");  // empty range
  EXPECT_DOUBLE_EQ(c.min_db, -70); EXPECT_DOUBLE_EQ(c.max_db, -20);
  c = parse_config("min_db=nan\nmax_db=-10\n", "h");
  EXPECT_DOUBLE_EQ(c.min_db, -70); EXPECT_DOUBLE_EQ(c.max_db, -20);
  c = parse_config("min_db=-80\nmax_db=inf\n", "h");
  EXPECT_DOUBLE_EQ(c.min_db, -70); EXPECT_DOUBLE_EQ(c.max_db, -20);
  c = parse_config("min_db=-80\n", "h");  // only one given, still ordered: accepted
  EXPECT_DOUBLE_EQ(c.min_db, -80); EXPECT_DOUBLE_EQ(c.max_db, -20);
}
TEST(Config, IdleOffAtLeastOneMinute) {
  EXPECT_EQ(parse_config("idle_off_min=0\n", "h").idle_off_min, 10);
  EXPECT_EQ(parse_config("idle_off_min=-5\n", "h").idle_off_min, 10);
  EXPECT_EQ(parse_config("idle_off_min=1\n", "h").idle_off_min, 1);
}
TEST(Config, AllowUnpairedIsCaseInsensitiveAndStrict) {
  for (const char* v : {"1", "true", "TRUE", "Yes", "on", "On"})
    EXPECT_TRUE(parse_config(std::string("allow_unpaired=0\nallow_unpaired=") + v + "\n", "h").allow_unpaired) << v;
  for (const char* v : {"0", "false", "False", "NO", "off", "OFF"})
    EXPECT_FALSE(parse_config(std::string("allow_unpaired=") + v + "\n", "h").allow_unpaired) << v;
  // Unrecognised: keep the default (true), not "anything but no".
  EXPECT_TRUE(parse_config("allow_unpaired=nope\n", "h").allow_unpaired);
  EXPECT_TRUE(parse_config("allow_unpaired=\n", "h").allow_unpaired);
}
TEST(Config, LogLevel) {
  EXPECT_EQ(parse_config("", "h").log_level, "warn");
  EXPECT_EQ(parse_config("log_level=debug\n", "h").log_level, "debug");
  EXPECT_EQ(parse_config("log_level = INFO\n", "h").log_level, "info");
  EXPECT_EQ(parse_config("log_level=error\n", "h").log_level, "error");
  EXPECT_EQ(parse_config("log_level=loud\n", "h").log_level, "warn");
  EXPECT_EQ(parse_config("log_level=debug\nlog_level=\n", "h").log_level, "debug");
}
