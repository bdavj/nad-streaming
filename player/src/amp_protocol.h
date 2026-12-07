#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ports.h"

struct AmpMessage {
  std::string key, value;
};

// Accumulates bytes from the amp UART and yields complete "Key=Value" lines.
// Lines end in CR or LF; lines without '=' are dropped. Pending partial lines are capped
// at 256 bytes; an overlong line is discarded entirely.
class LineSplitter {
 public:
  std::vector<AmpMessage> feed(std::string_view bytes);

 private:
  static constexpr size_t kMaxLine = 256;
  std::string buf_;
  bool discarding_ = false;  // overlong line: drop bytes until next CR/LF
};

std::string format_set(std::string_view key, std::string_view value);    // "\rK=V\r"
std::string format_query(std::string_view key);                          // "\rK?\r"
// Control chars -> ' ', truncated to max_bytes at a UTF-8 boundary.
std::string sanitize_text(std::string_view utf8, size_t max_bytes);
// Same, with no length limit (for keys/values headed to the wire).
std::string strip_control(std::string_view s);
std::optional<MediaAction> parse_media_action(std::string_view value);
