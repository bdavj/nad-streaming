#include "formats.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <string>

namespace {
constexpr std::array<uint32_t, 6> kRates{44100, 48000, 88200, 96000, 176400, 192000};

std::string_view trim(std::string_view s) {
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
  return s;
}

bool is_all(std::string_view s) {
  if (s.size() != 3) return false;
  return std::equal(s.begin(), s.end(), "all",
                    [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == b; });
}
}  // namespace

std::vector<sendspin::AudioSupportedFormatObject> build_formats(std::string_view spec) {
  std::array<bool, kRates.size()> want{};
  spec = trim(spec);
  bool any = false;
  if (!spec.empty() && !is_all(spec)) {
    while (!spec.empty()) {
      auto comma = spec.find(',');
      std::string_view tok = trim(spec.substr(0, comma));
      spec = comma == std::string_view::npos ? std::string_view{} : spec.substr(comma + 1);
      if (tok.empty()) continue;
      uint32_t rate = 0;
      auto [p, ec] = std::from_chars(tok.data(), tok.data() + tok.size(), rate);
      auto it = std::find(kRates.begin(), kRates.end(), rate);
      if (ec != std::errc{} || p != tok.data() + tok.size() || it == kRates.end()) {
        std::fprintf(stderr, "config: formats: ignoring '%.*s'\n", static_cast<int>(tok.size()),
                     tok.data());
        continue;
      }
      want[static_cast<size_t>(it - kRates.begin())] = true;
      any = true;
    }
    if (!any) std::fprintf(stderr, "config: formats: no usable rate; offering all\n");
  }
  if (!any) want.fill(true);

  std::vector<sendspin::AudioSupportedFormatObject> out;
  for (auto codec : {sendspin::SendspinCodecFormat::FLAC, sendspin::SendspinCodecFormat::PCM})
    for (uint8_t bits : {uint8_t{24}, uint8_t{16}})
      for (size_t i = 0; i < kRates.size(); ++i)
        if (want[i]) out.push_back({codec, 2, kRates[i], bits});
  return out;
}
