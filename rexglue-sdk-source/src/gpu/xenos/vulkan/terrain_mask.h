#pragma once

#include <cstdint>

namespace rex::gpu::vulkan {

// The Run resolves four 64 x 64 RGBA8 maps from an 80-pixel surface.
// A separate 64 x 32 pass also copies 16 KiB, so size alone is ambiguous.
constexpr bool IsTerrainMaskResolve(uint32_t bytes, uint32_t pitch, uint32_t info,
                                    uint32_t control, uint32_t surface) {
  // Swapped R/B, 8-in-32 byte order. The low two bits select color targets 0-3.
  return bytes == 64 * 64 * 4 && pitch == 0x00400040 && info == 0x01000302 &&
         (control & ~3u) == 0x00100000 && surface == 0x01000050;
}

}  // namespace rex::gpu::vulkan
