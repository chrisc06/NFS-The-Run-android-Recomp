#pragma once

#include <cstdint>

namespace nfs::copy {

// 82D51580 runs after the leading partial vectors. Leave its last 128 bytes
// and any tail to the translated code to reconstruct the live registers.
constexpr std::uint32_t PrefixBytes(std::uint32_t dst, std::uint32_t src, std::uint32_t size) {
  if (size < 256 || (dst & 127) || (src & 15)) return 0;
  // Do not cross a guest memory view or copy between physical aliases.
  constexpr auto view = 0x20000000u;
  if (size > view - dst % view || size > view - src % view) return 0;
  if (dst >= 0xA0000000u && src >= 0xA0000000u && dst / view != src / view) return 0;
  return (size & ~127u) - 128;
}

// In this loop the load and store byte reversals cancel. Preserve dcbzl
// before each group of eight vector loads, including when src overlaps dst.
// Capture all eight vectors before writing any of them.
inline void CopyPrefix(std::uint8_t* dst, const std::uint8_t* src, std::uint32_t bytes,
                       std::uint32_t size) {
  for (std::uint32_t offset = 0; offset < bytes; offset += 128) {
    if (size - offset > 256) __builtin_memset(dst + offset + 128, 0, 128);
    alignas(16) std::uint8_t block[128];
    __builtin_memcpy(block, src + offset, sizeof(block));
    __builtin_memcpy(dst + offset, block, sizeof(block));
  }
}

}  // namespace nfs::copy
