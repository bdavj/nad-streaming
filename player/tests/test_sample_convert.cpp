#include <gtest/gtest.h>

#include "sample_convert.h"

TEST(SampleConvert, PackedToS24) {
  const uint8_t in[] = {0x01, 0x02, 0x03, 0xFF, 0xFF, 0xFF};
  std::vector<int32_t> out;
  s24_packed_to_s24le32(in, out);
  ASSERT_EQ(out.size(), 2u);
  EXPECT_EQ(out[0], 0x030201);
  EXPECT_EQ(out[1], -1);
}

TEST(SampleConvert, ExtremesAndPartialTail) {
  const uint8_t in[] = {0x00, 0x00, 0x80, 0xFF, 0xFF, 0x7F, 0xAA, 0xBB};
  std::vector<int32_t> out;
  s24_packed_to_s24le32(in, out);
  ASSERT_EQ(out.size(), 2u);
  EXPECT_EQ(out[0], -8388608);
  EXPECT_EQ(out[1], 8388607);
}
