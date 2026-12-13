#pragma once

#include "mix_blocks.h"

namespace nfs::mix {

// 82FB6360 consumes four mono samples and writes four stereo pairs. Keep
// the last group in the guest loop to restore its scratch registers and CR6.
constexpr std::uint32_t StereoPrefix(std::uint32_t dst, std::uint32_t src, std::uint32_t groups) {
  if (groups < 2 || (dst & 15u) || (src & 3u)) return 0;
  auto remaining = [](std::uint32_t address) {
    return (address < 0xE0000000u ? 0xE0000000ull : 0x100000000ull) - address;
  };
  if (groups > remaining(src) / 16 || groups > remaining(dst) / 32) return 0;
  return groups - 1;
}

// Vector registers are stored in reverse word order relative to Load().
inline Floats ReverseLanes(Floats v) {
  return __builtin_shufflevector(v, v, 3, 2, 1, 0);
}

inline void StoreStereo(std::uint8_t* dst, Floats values) {
  const auto bytes = SwapWords(__builtin_bit_cast(Bytes, values));
  __builtin_memcpy(dst, &bytes, sizeof(bytes));
}

template <bool Accumulate>
inline void StereoRamp(std::uint8_t* dst, const std::uint8_t* src, std::uint32_t groups,
                       float* v0, float* v13, const float* v63) {
#pragma clang fp contract(off)
  Floats first, second, step;
  __builtin_memcpy(&first, v0, 16);
  __builtin_memcpy(&second, v13, 16);
  __builtin_memcpy(&step, v63, 16);
  first = ReverseLanes(first);
  second = ReverseLanes(second);
  step = ReverseLanes(step);
  for (; groups; --groups, src += 16, dst += 32) {
    const auto input = Load(src);
    auto a = __builtin_shufflevector(input, input, 0, 0, 1, 1) * first;
    auto b = __builtin_shufflevector(input, input, 2, 2, 3, 3) * second;
    if constexpr (Accumulate) {
      a += Load(dst);
      b += Load(dst + 16);
    }
    // The overwrite branch at 82FB639C uses the updated v0 to advance v13.
    first += step;
    second = (Accumulate ? second : first) + step;
    StoreStereo(dst, a);
    StoreStereo(dst + 16, b);
  }
  first = ReverseLanes(first);
  second = ReverseLanes(second);
  __builtin_memcpy(v0, &first, 16);
  __builtin_memcpy(v13, &second, 16);
}

}  // namespace nfs::mix
