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
// Lines end in CR or LF; lines without '=' are dropped.
class LineSplitter {
 public:
  std::vector<AmpMessage> feed(std::string_view bytes);

 private:
  std::string buf_;
};

std::string format_set(std::string_view key, std::string_view value);    // "\rK=V\r"
std::string format_query(std::string_view key);                          // "\rK?\r"
// Control chars -> ' ', truncated to max_bytes at a UTF-8 boundary.
std::string sanitize_text(std::string_view utf8, size_t max_bytes);
std::optional<MediaAction> parse_media_action(std::string_view value);
