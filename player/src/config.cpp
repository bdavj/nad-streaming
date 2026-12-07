#include "config.h"

#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <optional>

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

std::optional<bool> parse_bool(std::string_view v) {
  std::string s;
  for (char ch : v) s += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  if (s == "1" || s == "true" || s == "yes" || s == "on") return true;
  if (s == "0" || s == "false" || s == "no" || s == "off") return false;
  return std::nullopt;
}
}  // namespace

Config parse_config(std::string_view text, std::string default_name) {
  Config c;
  const Config defaults;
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
    else if (k == "log_level") {
      std::string l;
      for (char ch : v) l += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
      if (l == "debug" || l == "info" || l == "warn" || l == "error") c.log_level = l;
      else std::fprintf(stderr, "config: log_level=%.*s not understood; keeping default\n",
                        static_cast<int>(v.size()), v.data());
    }
    else if (k == "allow_unpaired") {
      if (auto b = parse_bool(v)) c.allow_unpaired = *b;
      else std::fprintf(stderr, "config: allow_unpaired=%.*s not understood; keeping default\n",
                        static_cast<int>(v.size()), v.data());
    }
  }
  if (!std::isfinite(c.min_db) || !std::isfinite(c.max_db) || !(c.min_db < c.max_db)) {
    std::fprintf(stderr, "config: need finite min_db < max_db (got %g, %g); using defaults\n",
                 c.min_db, c.max_db);
    c.min_db = defaults.min_db;
    c.max_db = defaults.max_db;
  }
  if (c.idle_off_min < 1) {
    std::fprintf(stderr, "config: idle_off_min must be >= 1 (got %d); using default\n", c.idle_off_min);
    c.idle_off_min = defaults.idle_off_min;
  }
  return c;
}
