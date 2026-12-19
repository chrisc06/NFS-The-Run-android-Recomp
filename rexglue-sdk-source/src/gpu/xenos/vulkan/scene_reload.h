#pragma once

#include <cstdint>
#include <cstdlib>

namespace rex::gpu::vulkan::scene_reload {

inline bool Enabled() {
#if defined(__ANDROID__)
  const char* mode = std::getenv("NFS_DIRECT_RELOAD");
  return mode && mode[0] == '1' && !mode[1];
#else
  return false;
#endif
}

// Only full-surface requests qualify. In particular a half resolve can
// point 64 KiB into an allocation, and two different formats alias it.
constexpr bool Matches(bool hdr, std::uint32_t base, std::uint32_t endian,
                       std::uint32_t width, std::uint32_t height) {
  constexpr std::uint32_t scene = 0x0CFE5000;
  constexpr std::uint32_t stride = 1024 * 576 * 4;
  if (!hdr) {
    return endian == 2 && width == 1024 && height == 560 && base >= scene &&
           base < scene + 4 * stride && (base - scene) % stride == 0;
  }
  return endian == 1 && ((base == scene && width == 1024 && height == 560) ||
                         (base == 0x0D8E5000 && width == 512 && height == 280) ||
                         (base == 0x0D8A5000 && width == 256 && height == 128));
}

// These two fixed RGBA16 surfaces use the same tiled 64-bit layout as HDR.
// The first address also carries depth data under a different texture key.
constexpr bool MatchesFixed(std::uint32_t base, std::uint32_t endian,
                            std::uint32_t width, std::uint32_t height) {
  return (base == 0x0DA25000 || base == 0x0DB65000) && endian == 1 &&
         width == 512 && height == 280;
}

inline bool PairedDepthEnabled() {
#if defined(__ANDROID__)
  const char* mode = std::getenv("NFS_PAIRED_DEPTH");
  return mode && mode[0] == '1' && !mode[1] && Enabled();
#else
  return false;
#endif
}

constexpr std::uint32_t kDepthBase = 0x0FEC0000;
constexpr bool IsDepthHalf(std::uint32_t base, std::uint32_t start, std::uint32_t length,
                           std::uint32_t width, std::uint32_t height, std::uint32_t pitch_tiles,
                           std::uint32_t x, std::uint32_t y, std::uint32_t endian) {
  // The right half starts 16 tiled columns (64 KiB) into the same allocation.
  return (base == kDepthBase || base == kDepthBase + 0x10000) && start == base &&
         length == 0x230000 && width == 512 && height == 560 && pitch_tiles == 32 &&
         !x && !y && endian == 2;
}

// Only the scene's D24FS8 texture. The shadow cascades use D24S8 UNORM.
constexpr bool MatchesDepth(std::uint32_t base, std::uint32_t endian,
                            std::uint32_t width, std::uint32_t height) {
  return base == kDepthBase && endian == 2 && width == 1024 && height == 560;
}

constexpr bool HasTiledLayout(bool rgba16, std::uint32_t width, std::uint32_t height,
                              std::uint32_t pitch, std::uint32_t bytes) {
  return pitch == width * (rgba16 ? 8u : 4u) && bytes == pitch * ((height + 31u) & ~31u);
}

}  // namespace rex::gpu::vulkan::scene_reload
