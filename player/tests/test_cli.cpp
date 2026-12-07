#include <gtest/gtest.h>

#include "cli.h"

namespace {
CliResult parse(std::vector<std::string> a) {
  a.insert(a.begin(), "sendspin-nad");
  return parse_cli(a);
}
}  // namespace

TEST(Cli, Defaults) {
  auto r = parse({});
  ASSERT_TRUE(r.error.empty());
  EXPECT_FALSE(r.version);
  EXPECT_EQ(r.opts.config_path, "/etc/sendspin-nad.conf");
  EXPECT_EQ(r.opts.state_dir, "/var/lib/sendspin-nad");
  EXPECT_EQ(r.opts.amp, "/dev/ttymxc1");
  EXPECT_EQ(r.opts.sink, SinkKind::Alsa);
}

TEST(Cli, AllOptions) {
  auto r = parse({"--config", "/tmp/c", "--state-dir", "/tmp/s", "--amp", "none", "--sink",
                  "wav:/tmp/out.wav"});
  ASSERT_TRUE(r.error.empty()) << r.error;
  EXPECT_EQ(r.opts.config_path, "/tmp/c");
  EXPECT_EQ(r.opts.state_dir, "/tmp/s");
  EXPECT_EQ(r.opts.amp, "none");
  EXPECT_EQ(r.opts.sink, SinkKind::Wav);
  EXPECT_EQ(r.opts.wav_path, "/tmp/out.wav");
}

TEST(Cli, EqualsFormAndVersion) {
  auto r = parse({"--amp=/dev/ttys004", "--sink=alsa", "--version"});
  ASSERT_TRUE(r.error.empty()) << r.error;
  EXPECT_TRUE(r.version);
  EXPECT_EQ(r.opts.amp, "/dev/ttys004");
}

TEST(Cli, Errors) {
  EXPECT_FALSE(parse({"--bogus"}).error.empty());
  EXPECT_FALSE(parse({"--amp"}).error.empty());           // missing value
  EXPECT_FALSE(parse({"--sink", "pulse"}).error.empty());  // unknown sink
  EXPECT_FALSE(parse({"--sink", "wav:"}).error.empty());   // empty path
  EXPECT_FALSE(parse({"--amp", ""}).error.empty());
}
