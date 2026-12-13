#pragma once

#include <bit>
#include <cstdint>
#include <cstring>

namespace rex::gpu::vulkan {

// Each set bit selects one float4, packed in ascending register order.
// Dynamic indexing marks all 256 entries used, so the register bank already
// has the exact layout required by the shader.
inline void PackFloatConstants(std::uint8_t* dst, const std::uint32_t* bank,
                               const std::uint64_t (&used)[4], std::uint32_t count) {
  constexpr auto stride = 4 * sizeof(std::uint32_t);
  if (count == 256) {
    std::memcpy(dst, bank, 256 * stride);
    return;
  }
  for (unsigned word = 0; word < 4; ++word) {
    for (auto bits = used[word]; bits; bits &= bits - 1) {
      const auto index = word * 64 + std::countr_zero(bits);
      std::memcpy(dst, bank + index * 4, stride);
      dst += stride;
    }
  }
}

}  // namespace rex::gpu::vulkan
