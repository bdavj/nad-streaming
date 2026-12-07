#include "config.h"

#include <charconv>

namespace {
std::string_view trim(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
  return s;
}

template <typename T>
void parse_num(std::string_view v, T& out) {
  T x{};
  auto [p, ec] = std::from_chars(v.data(), v.data() + v.size(), x);
  if (ec == std::errc{} && p == v.data() + v.size()) out = x;
}
}  // namespace

Config parse_config(std::string_view text, std::string default_name) {
  Config c;
  c.name = std::move(default_name);
  while (!text.empty()) {
    auto nl = text.find('\n');
    std::string_view line = trim(text.substr(0, nl));
    text = nl == std::string_view::npos ? std::string_view{} : text.substr(nl + 1);
    if (line.empty() || line.front() == '#') continue;
    auto eq = line.find('=');
    if (eq == std::string_view::npos) continue;
    std::string_view k = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
    if (k == "name") { if (!v.empty()) c.name = std::string(v); }
    else if (k == "idle_off_min") parse_num(v, c.idle_off_min);
    else if (k == "min_db") parse_num(v, c.min_db);
    else if (k == "max_db") parse_num(v, c.max_db);
    else if (k == "delay_us") parse_num(v, c.delay_us);
    else if (k == "formats") { if (!v.empty()) c.formats = std::string(v); }
    else if (k == "allow_unpaired") c.allow_unpaired = !(v == "0" || v == "false" || v == "no");
  }
  return c;
}
