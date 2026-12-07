#include <gtest/gtest.h>

#include "amp_protocol.h"

TEST(LineSplitter, HandlesSplitReadsAndJunk) {
  LineSplitter s;
  EXPECT_TRUE(s.feed("\rMain.Pow").empty());
  auto a = s.feed("er=On\r\r\nMain.Volume=-56.0\nnoequals\r");
  ASSERT_EQ(a.size(), 2u);
  EXPECT_EQ(a[0].key, "Main.Power"); EXPECT_EQ(a[0].value, "On");
  EXPECT_EQ(a[1].key, "Main.Volume"); EXPECT_EQ(a[1].value, "-56.0");
}
TEST(AmpProtocol, Formats) {
  EXPECT_EQ(format_set("Main.Source", "9"), "\rMain.Source=9\r");
  EXPECT_EQ(format_query("Main.Power"), "\rMain.Power?\r");
}
TEST(AmpProtocol, SanitizeStripsControlChars) {
  EXPECT_EQ(sanitize_text("x\rMain.Power=Off\n", 64), "x Main.Power=Off ");
}
TEST(AmpProtocol, SanitizeCutsAtUtf8Boundary) {
  EXPECT_EQ(sanitize_text("ab\xC3\xA9", 3), "ab");   // é is 2 bytes
  EXPECT_EQ(sanitize_text("ab\xC3\xA9", 4), "ab\xC3\xA9");
}
TEST(AmpProtocol, MediaActions) {
  EXPECT_EQ(parse_media_action("SkipForward"), MediaAction::Next);
  EXPECT_EQ(parse_media_action("SkipBack"), MediaAction::Previous);
  EXPECT_EQ(parse_media_action("Play"), MediaAction::Play);
  EXPECT_EQ(parse_media_action("Pause"), MediaAction::Pause);
  EXPECT_EQ(parse_media_action("Stop"), MediaAction::Stop);
  EXPECT_FALSE(parse_media_action("Bogus").has_value());
}

TEST(LineSplitter, DropsOverlongLine) {
  LineSplitter sp;
  auto a = sp.feed(std::string(300, 'A'));
  EXPECT_TRUE(a.empty());
  auto m = sp.feed("\rMain.Power=On\r");
  ASSERT_EQ(m.size(), 1u);
  EXPECT_EQ(m[0].key, "Main.Power");
  EXPECT_EQ(m[0].value, "On");
}

TEST(LineSplitter, DropsOverlongLineWithEquals) {
  LineSplitter sp;
  // Would parse as a message if the buffer were unbounded.
  EXPECT_TRUE(sp.feed("Main.Title=" + std::string(300, 'A')).empty());
  EXPECT_TRUE(sp.feed("BBB").empty());  // still discarding
  auto m = sp.feed("\rMain.Mute=On\r");
  ASSERT_EQ(m.size(), 1u);
  EXPECT_EQ(m[0].key, "Main.Mute");
}
