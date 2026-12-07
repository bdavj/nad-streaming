#pragma once
#include <string>
#include <vector>

enum class SinkKind { Alsa, Wav };

struct CliOptions {
  std::string config_path{"/etc/sendspin-nad.conf"};
  std::string state_dir{"/var/lib/sendspin-nad"};
  std::string amp{"/dev/ttymxc1"};  // device path, or "none"
  SinkKind sink{SinkKind::Alsa};
  std::string wav_path;  // for SinkKind::Wav
};

struct CliResult {
  CliOptions opts;
  bool version = false;
  std::string error;  // non-empty: usage error
};

// argv[0] is skipped. Accepts "--opt value" and "--opt=value".
CliResult parse_cli(const std::vector<std::string>& args);

extern const char* const kUsage;
