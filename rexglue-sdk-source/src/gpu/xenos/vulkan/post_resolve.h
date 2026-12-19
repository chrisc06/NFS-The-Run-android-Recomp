#pragma once

#include <cstdint>
#include <cstdlib>

namespace rex::gpu::vulkan::post_resolve {

inline bool Enabled() {
#if defined(__ANDROID__)
  const char* mode = std::getenv("NFS_FUSED_POST");
  return mode && mode[0] == '1' && !mode[1];
#else
  return false;
#endif
}

inline bool HdrEnabled() {
#if defined(__ANDROID__)
  const char* mode = std::getenv("NFS_FUSED_HDR");
  return mode && mode[0] == '1' && !mode[1];
#else
  return false;
#endif
}

// The scene shares its allocation with two earlier RGBA8 surfaces. Only
// a complete 7e3 -> RGBA16F resolve can use this fixed-pitch conversion.
constexpr bool IsHdrCopy(std::uint32_t base, std::uint32_t start, std::uint32_t bytes,
                         std::uint32_t width, std::uint32_t height, std::uint32_t pitch_tiles,
                         std::uint32_t offset_x, std::uint32_t offset_y) {
  return base == 0x0CFE5000 && start == base && bytes == 1024 * 576 * 8 &&
         width == 1024 && height == 560 && pitch_tiles == 32 && !offset_x && !offset_y;
}

// Only the observed post-processing chains. A dispatch covers an entire
// level in groups of 8x8, leaving the rest of the 32x32 tiles untouched.
constexpr bool IsLevel(bool fixed, std::uint32_t width, std::uint32_t height) {
  if (fixed) {
    return (width == 512 && height == 280) || (width == 256 && height == 144) ||
           (width == 128 && height == 72) || (width == 64 && height == 40) ||
           (width == 32 && height == 24) || (width == 16 && height == 8);
  }
  return (width == 256 && height == 128) || (width == 128 && height == 64) ||
         (width == 64 && height == 32) || (width == 32 && height == 16) ||
         (width == 16 && height == 8) || (width == 8 && height == 8);
}

constexpr bool IsCopy(bool fixed, std::uint32_t base, std::uint32_t start, std::uint32_t bytes,
                      std::uint32_t width, std::uint32_t height, std::uint32_t pitch_tiles,
                      std::uint32_t offset_x, std::uint32_t offset_y) {
  return base == start && !(base & 4095u) && !offset_x && !offset_y &&
         IsLevel(fixed, width, height) && pitch_tiles == (width + 31) / 32 &&
         bytes == pitch_tiles * ((height + 31) / 32) * 8192u;
}

// GetCopyEDRAMTileSpan already advances the base for every 40 pixels of
// the horizontal offset, even though the register uses an 80-pixel unit.
constexpr std::uint32_t SourceX(std::uint32_t delta_x, std::uint32_t offset_x_div_8) {
  return delta_x * 40 + (offset_x_div_8 * 8) % 40;
}

}  // namespace rex::gpu::vulkan::post_resolve
