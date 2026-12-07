#pragma once
#include <sendspin/config.h>

#include <string_view>
#include <vector>

// Advertised formats in priority order: FLAC then PCM, x 24 then 16 bits,
// x {44100, 48000, 88200, 96000, 176400, 192000}, 2 channels.
// spec is "all" (any case) or a comma list of those rates; unknown tokens are ignored
// with a warning, and a list that leaves nothing falls back to all.
std::vector<sendspin::AudioSupportedFormatObject> build_formats(std::string_view spec);
