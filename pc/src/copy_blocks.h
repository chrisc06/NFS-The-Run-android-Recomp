#pragma once

#include <cstdint>
#if defined(__aarch64__)
#include <arm_neon.h>
#endif

namespace nfs::copy {

// 82D51580 runs after the leading partial vectors. Leave partial tails to the guest.
constexpr std::uint32_t BlockBytes(std::uint32_t dst, std::uint32_t src, std::uint32_t size) {
  if (size < 128 || (dst & 127) || (src & 15)) return 0;
  // Do not cross a guest memory view or copy between physical aliases.
  constexpr auto view = 0x20000000u;
  if (size > view - dst % view || size > view - src % view) return 0;
  if (dst >= 0xA0000000u && src >= 0xA0000000u && dst / view != src / view) return 0;
  return size & ~127u;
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

#if defined(__aarch64__)
// The last group also leaves eight byte-reversed vectors in the guest.
// Save the source once, even if a store overwrites part of it.
template <class Context>
inline void LastBlock(Context& ctx, std::uint8_t* dst, const std::uint8_t* src) {
  alignas(16) std::uint8_t block[128];
  __builtin_memcpy(block, src, 128);
  __builtin_memcpy(dst, block, 128);
  const auto reverse = [&](auto& reg, unsigned offset) {
    auto halves = vrev64q_u8(vld1q_u8(block + offset));
    vst1q_u8(reg.u8, vextq_u8(halves, halves, 8));
  };
  reverse(ctx.v61, 0);
  reverse(ctx.v60, 16);
  reverse(ctx.v59, 32);
  reverse(ctx.v58, 48);
  reverse(ctx.v57, 64);
  reverse(ctx.v56, 80);
  reverse(ctx.v55, 96);
  reverse(ctx.v54, 112);
}
#endif

}  // namespace nfs::copy
