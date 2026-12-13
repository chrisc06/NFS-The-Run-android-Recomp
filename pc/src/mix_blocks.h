#pragma once

#include <cstdint>

namespace nfs::mix {

// Leave the final 128 bytes to the generated loop at 82D8D324. It rebuilds
// the vector registers, counters and condition flags before returning.
constexpr std::uint32_t PrefixBytes(std::uint32_t dst, std::uint32_t src, std::uint32_t end) {
  if ((dst | src | end) & 127u || end <= src || end - src <= 128) return 0;
  const auto bytes = end - src - 128;
  // REX_RAW_ADDR can add one page at the E0000000 guest mapping boundary.
  const auto fits = [bytes](std::uint32_t start) {
    return start < 0xE0000000u ? bytes <= 0xE0000000u - start : bytes - 1 <= UINT32_MAX - start;
  };
  return fits(dst) && fits(src) ? bytes : 0;
}

// Keep unusual scale values on the original path, including NaN payloads.
inline bool FiniteScale(float scale) {
  return (__builtin_bit_cast(std::uint32_t, scale) & 0x7F800000u) != 0x7F800000u;
}

using Bytes = std::uint8_t __attribute__((vector_size(16)));
using Floats = float __attribute__((vector_size(16)));

// The scale is broadcast, so only the byte order within each float matters.
inline Bytes SwapWords(Bytes v) {
  return __builtin_shufflevector(v, v, 3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
}

inline Floats Load(const std::uint8_t* src) {
  Bytes v;
  __builtin_memcpy(&v, src, sizeof(v));
  return __builtin_bit_cast(Floats, SwapWords(v));
}

inline void MixPrefix(std::uint8_t* dst, const std::uint8_t* src, std::uint32_t bytes, float scale) {
#pragma clang fp contract(off)
  // vmaddfp in this translation rounds the multiply before the addition.
  // Aligned ranges can overlap across blocks. Process them in guest order.
  for (std::uint32_t offset = 0; offset < bytes; offset += 128) {
    Floats values[8];
#pragma clang loop unroll(full)
    for (unsigned i = 0; i < 8; ++i) {
      const auto pos = offset + i * 16;
      values[i] = scale * Load(src + pos) + Load(dst + pos);
    }
    for (unsigned i = 0; i < 8; ++i) {
      const auto v = SwapWords(__builtin_bit_cast(Bytes, values[i]));
      __builtin_memcpy(dst + offset + i * 16, &v, sizeof(v));
    }
  }
}

}  // namespace nfs::mix
