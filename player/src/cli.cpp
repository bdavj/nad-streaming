#include "cli.h"

#include <string_view>

const char* const kUsage =
    "usage: sendspin-nad [--config PATH] [--state-dir DIR] [--amp DEV|none]\n"
    "                    [--sink alsa|wav:PATH] [--version]\n";

CliResult parse_cli(const std::vector<std::string>& args) {
  CliResult r;
  for (size_t i = 1; i < args.size(); ++i) {
    std::string_view a = args[i];
    if (a == "--version") {
      r.version = true;
      continue;
    }
    std::string name(a), value;
    bool has_value = false;
    if (auto eq = a.find('='); a.rfind("--", 0) == 0 && eq != std::string_view::npos) {
      name = std::string(a.substr(0, eq));
      value = std::string(a.substr(eq + 1));
      has_value = true;
    }
    if (name != "--config" && name != "--state-dir" && name != "--amp" && name != "--sink") {
      r.error = "unknown option: " + std::string(a);
      return r;
    }
    if (!has_value) {
      if (i + 1 >= args.size()) {
        r.error = "missing value for " + name;
        return r;
      }
      value = args[++i];
    }
    if (value.empty()) {
      r.error = "empty value for " + name;
      return r;
    }
    if (name == "--config") r.opts.config_path = value;
    else if (name == "--state-dir") r.opts.state_dir = value;
    else if (name == "--amp") r.opts.amp = value;
    else if (value == "alsa") r.opts.sink = SinkKind::Alsa;
    else if (value.rfind("wav:", 0) == 0 && value.size() > 4) {
      r.opts.sink = SinkKind::Wav;
      r.opts.wav_path = value.substr(4);
    } else {
      r.error = "bad --sink (want alsa or wav:PATH): " + value;
      return r;
    }
  }
  return r;
}
