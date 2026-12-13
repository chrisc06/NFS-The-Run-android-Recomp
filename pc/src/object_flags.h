#pragma once

#include <cstdint>

namespace nfs::visibility {

// 82D037C0 tests bit 15 of the halfword at offset 4 in each 8-byte entry.
// Enter only after the guest finds an inactive object with r27 == 0. Read
// each subsequent flag once. Stop on the first enabled object, or on the
// last inactive one so the guest still performs the final loop increment.
template <typename Context, typename LoadHalf>
inline bool AdvanceInactiveObjects(Context& ctx, LoadHalf load) {
  const auto remaining = ctx.r26.u32 - ctx.r31.u32;
  std::uint32_t skipped = 0;
  bool active = false;
  while (skipped + 1 < remaining) {
    ++skipped;
    if (load(ctx.r30.u32 + skipped * 8u + 4u) & 0x8000u) {
      active = true;
      break;
    }
  }
  ctx.r31.u64 += skipped;
  ctx.r30.u64 += std::uint64_t{skipped} * 8;
  ctx.r29.u64 += std::uint64_t{skipped} * 80;
  return active;
}

}  // namespace nfs::visibility
