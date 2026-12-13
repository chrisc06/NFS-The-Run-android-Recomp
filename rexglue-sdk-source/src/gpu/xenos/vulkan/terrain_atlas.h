#pragma once

#include <cstdint>
#include <cstring>

#include "export_delta.h"

namespace rex::gpu::vulkan {

// Each 32-row band of a 64 by 64 block export spans two 32 by 32
// tiles. The next band starts one 512-block pitch of tiles later.
struct TerrainAtlas {
  static constexpr uint32_t kBand = 64 * 32 * 16;
  static constexpr uint32_t kStride = 512 * 32 * 16;
  static constexpr uint32_t kStaging = 4 * kBand;

  // The rectangle spans [0, 1] in UV. The vertex shader doubles it,
  // so the pixel centers select tile coordinates 0 or 1 on each axis.
  // The 32 x 32 R16 lookup supplies the low ten bits of a block index.
  // The pixel shader adds 1024 * tile_x + 16384 * tile_y, then exports
  // two adjacent 8-byte chunks per block.
  static bool Matches(const uint32_t* vs, const uint32_t* ps, const uint8_t* vertices,
                      const uint8_t* indices, const uint8_t* lookup) {
    if (!vertices || !indices || !lookup) return false;
    constexpr uint32_t one = 0x3F800000, two = 0x40000000;
    constexpr uint32_t transform[] = {one, 0, 0, 0, 0, one, 0, 0, 0, 0, 0x3E800000, 0x80000000,
                                      0, 0, 0, one, two, two};
    if (std::memcmp(vs, transform, sizeof(transform)) || ps[0] != 0x44800000 ||
        ps[1] != 0x46800000 || ps[5] != 0x4B000000 || ps[6] != 0x4B021A51 ||
        ps[7] != 0x4B020000 || ps[254 * 4 + 2] != 0 || ps[254 * 4 + 3] != one) {
      return false;
    }
    // Guest buffers are big-endian. Verify all four corners, including
    // the UV flip, before relying on the interpolated coordinate range.
    constexpr uint8_t order[] = {0, 0, 0, 2, 0, 3};
    if (std::memcmp(indices, order, sizeof(order))) return false;
    for (uint32_t corner = 0; corner < 4; ++corner) {
      const bool right = corner & 1, top = corner & 2;
      constexpr uint32_t plus = 0x0000803F, minus = 0x000080BF;
      const uint32_t expected[] = {right ? plus : minus, top ? plus : minus, 0,
                                   right ? plus : 0, top ? 0 : plus};
      if (std::memcmp(vertices + 20 * corner, expected, sizeof(expected))) return false;
    }
    // Only the first 1 KiB of each 2 KiB half belongs to this tiled R16 image.
    uint8_t high = 0;
    for (uint32_t i = 0; i < 1024; i += 2) high |= lookup[i] | lookup[2048 + i];
    return high < 4;
  }

  // Stage each band's after and before images together for MergeExportDelta.
  template <typename Region>
  static void Regions(Region (&regions)[2], uint32_t base, bool before) {
    for (uint32_t i = 0; i < 2; ++i) {
      regions[i].srcOffset = base + i * kStride;
      regions[i].dstOffset = (2 * i + uint32_t(before)) * kBand;
      regions[i].size = kBand;
    }
  }

  static uint32_t Merge(uint8_t* dst, const uint8_t* staging) {
    const auto first = MergeExportDelta(dst, staging, kBand);
    return first + MergeExportDelta(dst + kStride, staging + 2 * kBand, kBand);
  }
};

}  // namespace rex::gpu::vulkan
