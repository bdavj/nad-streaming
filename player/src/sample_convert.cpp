#include "sample_convert.h"

void s24_packed_to_s24le32(std::span<const uint8_t> in, std::vector<int32_t>& out) {
  const size_t n = in.size() / 3;
  out.resize(n);
  for (size_t i = 0; i < n; ++i) {
    const uint8_t* p = in.data() + i * 3;
    uint32_t v = uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16);
    if (v & 0x800000u) v |= 0xFF000000u;
    out[i] = static_cast<int32_t>(v);
  }
}
