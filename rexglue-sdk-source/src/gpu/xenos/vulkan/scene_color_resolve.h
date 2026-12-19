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

inline bool HalvesEnabled() {
#if defined(__ANDROID__)
  const char* mode = std::getenv("NFS_FUSED_HALVES");
  return mode && mode[0] == '1' && !mode[1];
#else
  return false;
#endif
}

// Four observed 1024x560 G-buffer surfaces, each allocated as 1024x576.
// Each half starts on a 32x32 tile. Right halves begin 16 tiles later.
constexpr std::uint32_t kHalfOffset = 16 * 32 * 32 * 4;
constexpr std::uint32_t kHalfExtent = kBytes - kHalfOffset;

constexpr bool IsHalfBase(std::uint32_t base) {
  constexpr std::uint32_t first = 0x0CFE5000;
  if (base < first || base >= first + 4 * kBytes) return false;
  const auto offset = (base - first) % kBytes;
  return offset == 0 || offset == kHalfOffset;
}

// Only the two RGBA8 surfaces outside the aliased full HDR allocation.
// A zero result keeps the regular buffer-only resolve.
constexpr std::uint32_t PairedBase(std::uint32_t base) {
  if (base == 0x0D465000 || base == 0x0D465000 + kHalfOffset) return 0x0D465000;
  if (base == 0x0D6A5000 || base == 0x0D6A5000 + kHalfOffset) return 0x0D6A5000;
  return 0;
}

// The global memory watch reports inclusive byte ranges. Zero means idle.
constexpr bool OverlapsPair(std::uint32_t surface, std::uint32_t first, std::uint32_t last) {
  return surface && first < surface + kBytes && last >= surface;
}

inline bool PairedEnabled() {
#if defined(__ANDROID__)
  const char* mode = std::getenv("NFS_PAIRED_HALVES");
  return mode && mode[0] == '1' && !mode[1] && HalvesEnabled();
#else
  return false;
#endif
}

constexpr bool IsHalfCopy(std::uint32_t base, std::uint32_t start, std::uint32_t length,
                          std::uint32_t width, std::uint32_t height, std::uint32_t pitch_tiles,
                          std::uint32_t x, std::uint32_t y, std::uint32_t endian) {
  return endian == 2 && IsHalfBase(base) && start == base && length == kHalfExtent &&
         width == kWidth / 2 && height == 560 && pitch_tiles == kWidth / 32 && !x && !y;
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
