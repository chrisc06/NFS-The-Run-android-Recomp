#pragma once

#include <cstdint>

namespace rex::gpu::vulkan {

// The Run uses a 4x rectangle to clear an area of the 1x depth surface.
// Each 40x8 guest pixel tile covers the same 80x16 samples at 1x. Only
// whole tiles are interchangeable without knowing the within-tile swizzle.
struct DepthTileClear {
  uint32_t pitch, left, top, width, height;
  bool clear_depth, clear_stencil;
  float depth;

  // A combined draw keeps its original color pipeline. Only separate
  // non-wrapping tile ranges whose full row spans don't intersect.
  bool CanSplitColor(uint32_t color_base, uint32_t depth_base, bool color_64bpp,
                     uint32_t color_height) const {
    if (!clear_depth || !clear_stencil || left || top || color_height != height * 8) return false;
    const uint32_t depth_tiles = pitch * height;
    const uint32_t color_tiles = depth_tiles << unsigned(color_64bpp);
    return color_base < 2048 && depth_base < 2048 &&
           color_base + color_tiles <= 2048 && depth_base + depth_tiles <= 2048 &&
           (color_base + color_tiles <= depth_base || depth_base + depth_tiles <= color_base);
  }

  static bool Decode(const float (&xyz)[9], uint32_t pitch_pixels,
                     uint32_t clip_width, uint32_t clip_height,
                     uint32_t depth_control, bool float_depth, DepthTileClear& out) {
    // Always pass and replace the selected planes. In particular 0x76
    // disables stencil, so the existing stencil bytes must survive.
    if (depth_control != 0x8701 && depth_control != 0x8777 && depth_control != 0x76) return false;
    if (!pitch_pixels || pitch_pixels > 4096 || pitch_pixels % 40) return false;
    const float l = xyz[0], t = xyz[1], r = xyz[3], b = xyz[7], z = xyz[2];
    if (!(l >= 0 && t >= 0 && r > l && b > t && r <= pitch_pixels &&
          r <= clip_width && b <= clip_height && b <= 4096)) return false;
    if (xyz[4] != t || xyz[6] != r || xyz[5] != z || xyz[8] != z) return false;
    const auto x0 = uint32_t(l) / 40, x1 = uint32_t(r) / 40;
    const auto y0 = uint32_t(t) / 8, y1 = uint32_t(b) / 8;
    if (float(x0 * 40) != l || float(x1 * 40) != r ||
        float(y0 * 8) != t || float(y1 * 8) != b) return false;
    // Fixed-point clears can bias zero slightly below the near plane.
    // The caller only accepts negative Z when depth clamping is enabled.
    if (z != 0.0f && (float_depth || (z != 1.0f && !(z >= -0x1p-27f && z < 0)))) return false;
    const uint32_t pitch = pitch_pixels / 40;
    if ((y1 - 1) * pitch + x1 > 2048) return false;
    out = {pitch, x0, y0, x1 - x0, y1 - y0, depth_control != 0x8701,
           depth_control != 0x76, z > 0 ? 1.0f : 0.0f};
    return true;
  }
};

}  // namespace rex::gpu::vulkan
