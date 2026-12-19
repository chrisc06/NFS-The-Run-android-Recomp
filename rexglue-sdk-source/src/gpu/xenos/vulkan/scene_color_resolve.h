#pragma once

#include <cstdint>
#include <cstdlib>

namespace rex::gpu::vulkan::scene_color {

constexpr std::uint32_t kWidth = 1024, kHeight = 576;
constexpr std::uint32_t kBytes = kWidth * kHeight * 4;
constexpr std::uint32_t kIntermediate = 0x1F120000;
constexpr std::uint32_t kPresentation = 0x1F7E0000;

inline bool Enabled() {
#if defined(__ANDROID__)
  const char* mode = std::getenv("NFS_FUSED_COLOR");
  return mode && mode[0] == '1' && !mode[1];
#else
  return false;
#endif
}

constexpr bool Matches(std::uint32_t base, std::uint32_t endian) {
  return (base == kIntermediate && endian == 2) || (base == kPresentation && endian == 0);
}

constexpr bool IsFullCopy(std::uint32_t base, std::uint32_t start, std::uint32_t length,
                          std::uint32_t width, std::uint32_t height, std::uint32_t pitch_tiles,
                          std::uint32_t x, std::uint32_t y, std::uint32_t endian, bool swap) {
  return swap && Matches(base, endian) && start == base && length == kBytes &&
         width == kWidth && height == kHeight && pitch_tiles == kWidth / 32 && !x && !y;
}

}  // namespace rex::gpu::vulkan::scene_color
