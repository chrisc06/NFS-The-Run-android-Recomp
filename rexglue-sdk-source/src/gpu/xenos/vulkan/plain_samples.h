#pragma once

#include <cstdint>

namespace rex::gpu::vulkan {

// Check the current draw, not the previous RequestTextures bindings. All four
// input signs must be unsigned, so any swizzle (including 0/1) stays unsigned.
// Fractional sampling also guarantees that the integer scale is zero.
template <typename Bindings, typename ReadFetch>
bool CanUsePlainSamples(const Bindings& bindings, ReadFetch read_fetch) {
  std::uint32_t checked = 0;
  for (const auto& binding : bindings) {
    const auto index = binding.fetch_constant;
    if (index >= 32) return false;
    const auto bit = std::uint32_t{1} << index;
    if (checked & bit) continue;
    const auto fetch = read_fetch(index);
    if (fetch.type != decltype(fetch.type)::kTexture || fetch.num_format ||
        ((fetch.dword_0 >> 2) & 0xFFu)) {
      return false;
    }
    checked |= bit;
  }
  return checked != 0;
}

}  // namespace rex::gpu::vulkan
