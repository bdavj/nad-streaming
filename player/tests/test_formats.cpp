#include <gtest/gtest.h>

#include "formats.h"

using sendspin::SendspinCodecFormat;

TEST(Formats, AllInPriorityOrder) {
  auto f = build_formats("all");
  ASSERT_EQ(f.size(), 24u);  // 2 codecs x 2 depths x 6 rates
  EXPECT_EQ(f[0].codec, SendspinCodecFormat::FLAC);
  EXPECT_EQ(f[0].bit_depth, 24);
  EXPECT_EQ(f[0].sample_rate, 44100u);
  EXPECT_EQ(f[0].channels, 2);
  EXPECT_EQ(f[5].sample_rate, 192000u);
  EXPECT_EQ(f[6].bit_depth, 16);
  EXPECT_EQ(f[6].sample_rate, 44100u);
  EXPECT_EQ(f[12].codec, SendspinCodecFormat::PCM);
  EXPECT_EQ(f[12].bit_depth, 24);
  EXPECT_EQ(f[23].codec, SendspinCodecFormat::PCM);
  EXPECT_EQ(f[23].bit_depth, 16);
  EXPECT_EQ(f[23].sample_rate, 192000u);
}

TEST(Formats, RateListFilters) {
  auto f = build_formats(" 96000, 44100 ");
  ASSERT_EQ(f.size(), 8u);
  for (auto& x : f) EXPECT_TRUE(x.sample_rate == 44100 || x.sample_rate == 96000);
  EXPECT_EQ(f[0].sample_rate, 44100u);  // priority order kept, not list order
  EXPECT_EQ(f[1].sample_rate, 96000u);
}

TEST(Formats, UnknownTokensIgnoredEmptyFallsBackToAll) {
  EXPECT_EQ(build_formats("48000,12345,abc").size(), 4u);
  EXPECT_EQ(build_formats("12345").size(), 24u);
  EXPECT_EQ(build_formats("").size(), 24u);
  EXPECT_EQ(build_formats("ALL").size(), 24u);
}
