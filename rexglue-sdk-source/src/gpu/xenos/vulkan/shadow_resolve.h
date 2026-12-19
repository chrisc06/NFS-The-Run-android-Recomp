#pragma once

#include <cstdint>
#include <cstdlib>

namespace rex::gpu::vulkan::shadow {

// Specialize only the three known opening-race cascades. The compute shader
// writes both their tiled D24S8 backing and the R32F image sampled by the game.
constexpr std::uint32_t kFirst = 0x0C2A5000;
constexpr std::uint32_t kSize = 1024;
constexpr std::uint32_t kBytes = kSize * kSize * 4;
constexpr std::uint32_t kEnd = kFirst + 3 * kBytes;

inline bool Enabled() {
#if defined(__ANDROID__)
  const char* mode = std::getenv("NFS_FUSED_SHADOWS");
  return mode && mode[0] == '1' && !mode[1];
#else
  return false;
#endif
}

constexpr bool IsCascade(std::uint32_t base) {
  return base >= kFirst && base < kEnd && (base - kFirst) % kBytes == 0;
}

constexpr bool Overlaps(std::uint32_t base, std::uint32_t length,
                        std::uint32_t start = kFirst, std::uint32_t end = kEnd) {
  return length && base < end && std::uint64_t(base) + length > start;
}

constexpr bool IsFullCopy(std::uint32_t base, std::uint32_t start, std::uint32_t length,
                          std::uint32_t width, std::uint32_t height,
                          std::uint32_t pitch_tiles, std::uint32_t x, std::uint32_t y) {
  return IsCascade(base) && start == base && length == kBytes && width == kSize &&
         height == kSize && pitch_tiles == kSize / 32 && !x && !y;
}

}  // namespace rex::gpu::vulkan::shadow
