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

// On the Find X10 the residual word loops and sustained bulk copies benefit.
// Calling memcpy for just one prefix block costs more than the saved work.
constexpr bool ScalarSizeCandidate(std::uint32_t size) {
  return (size >= 32 && size < 128) || size >= 512;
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

}  // namespace nfs::copy
