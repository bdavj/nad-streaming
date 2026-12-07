#include "amp_protocol.h"

std::vector<AmpMessage> LineSplitter::feed(std::string_view bytes) {
  std::vector<AmpMessage> out;
  for (char c : bytes) {
    if (c != '\r' && c != '\n') {
      if (discarding_) continue;
      if (buf_.size() >= kMaxLine) {
        buf_.clear();
        discarding_ = true;
        continue;
      }
      buf_.push_back(c);
      continue;
    }
    discarding_ = false;
    if (!buf_.empty()) {
      auto eq = buf_.find('=');
      if (eq != std::string::npos && eq > 0)
        out.push_back({buf_.substr(0, eq), buf_.substr(eq + 1)});
      buf_.clear();
    }
  }
  return out;
}

std::string format_set(std::string_view key, std::string_view value) {
  std::string s = "\r";
  s += key;
  s += '=';
  s += value;
  s += '\r';
  return s;
}

std::string format_query(std::string_view key) {
  std::string s = "\r";
  s += key;
  s += "?\r";
  return s;
}

std::string sanitize_text(std::string_view utf8, size_t max_bytes) {
  size_t n = utf8.size() < max_bytes ? utf8.size() : max_bytes;
  // If the cut lands inside a multi-byte sequence, back up to its lead byte and drop it.
  if (n < utf8.size()) {
    while (n > 0 && (static_cast<unsigned char>(utf8[n]) & 0xC0) == 0x80) --n;
  }
  std::string out(utf8.substr(0, n));
  for (char& c : out) {
    unsigned char u = static_cast<unsigned char>(c);
    if (u < 0x20 || u == 0x7F) c = ' ';
  }
  return out;
}

std::optional<MediaAction> parse_media_action(std::string_view value) {
  if (value == "SkipForward") return MediaAction::Next;
  if (value == "SkipBack") return MediaAction::Previous;
  if (value == "Play") return MediaAction::Play;
  if (value == "Pause") return MediaAction::Pause;
  if (value == "Stop") return MediaAction::Stop;
  return std::nullopt;
}

std::string strip_control(std::string_view s) {
  std::string out(s);
  for (char& c : out) {
    unsigned char u = static_cast<unsigned char>(c);
    if (u < 0x20 || u == 0x7F) c = ' ';
  }
  return out;
}
