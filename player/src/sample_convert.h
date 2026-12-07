#pragma once
#include <cstdint>
#include <span>
#include <vector>

// 3-byte little-endian packed samples -> int32, sign-extended from 24 bits.
// Trailing partial sample bytes are ignored.
void s24_packed_to_s24le32(std::span<const uint8_t> in, std::vector<int32_t>& out);
