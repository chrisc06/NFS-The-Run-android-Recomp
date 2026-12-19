#pragma once

#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace nfs::copy {

inline bool ScalarCopyEnabled() {
  static const bool enabled = [] {
    const char* mode = std::getenv("NFS_SCALAR_COPY");
    return mode && mode[0] == '1' && !mode[1];
  }();
  return enabled;
}

// On the Find X10, different offsets modulo eight use the slower word
// or byte loops. Matching offsets only benefit at these measured sizes.
constexpr bool ScalarSizeCandidate(std::uint32_t dst, std::uint32_t src, std::uint32_t size) {
  return size >= 32 && (((dst ^ src) & 7u) != 0 || size >= 512 || (size >= 96 && size < 128));
}

constexpr bool CanCopyScalar(std::uint32_t dst, std::uint32_t src, std::uint32_t size) {
  // Only ordinary virtual heaps. From 0x7F000000 onward the GPU writeback,
  // XEX and physical views contain aliases even between disjoint addresses.
  constexpr auto valid = [](std::uint32_t start, std::uint32_t bytes) {
    if (start < 0x10000u || start >= 0x7F000000u) return false;
    const auto end = start < 0x40000000u ? 0x40000000u : 0x7F000000u;
    return bytes <= end - start;
  };
  if (size < 16 || !valid(dst, size) || !valid(src, size)) return false;
  return (dst < src ? src - dst : dst - src) >= size;
}

// The update-form pointers are biased by one element on entry. Each loop's
// last iteration regenerates its scratch registers, comparisons and CTR.
// Keep that iteration and the remaining partial words in translated code.
template <class Context, class Address>
[[gnu::always_inline]] inline void ScalarPrefix(Context& ctx, std::uint32_t width,
                                                std::uint32_t group, Address address) {
  if (ctx.ctr.u32 <= 1) return;
  const auto bytes = (ctx.ctr.u32 - 1) * group;
  if (bytes < 16) return;
  std::memcpy(address(ctx.r3.u32 + width), address(ctx.r4.u32 + width), bytes);
  ctx.r3.u32 += bytes;
  ctx.r4.u32 += bytes;
  ctx.ctr.u64 = 1;
}

// These 128-byte loops enter with a positive block count in CTR and
// process four elements per inner iteration. Leave the final iteration
// to restore the guest registers before the original tail handling.
template <std::uint32_t Width, class Context, class Address>
[[gnu::always_inline]] inline void ScalarBlockPrefix(Context& ctx, Address address) {
  static_assert(Width == 1 || Width == 4);
  const auto bytes = ctx.ctr.u32 * 128u - 4u * Width;
  std::memcpy(address(ctx.r3.u32 + Width), address(ctx.r4.u32 + Width), bytes);
  if constexpr (Width == 4) {
    ctx.r3.u32 += bytes;
    ctx.r4.u32 += bytes;
  } else {
    ctx.r3.u64 += bytes;
    ctx.r4.u64 += bytes;
  }
  ctx.ctr.u64 = 1;
  ctx.r6.u64 = 1;
}

}  // namespace nfs::copy
