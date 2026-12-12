#pragma once

#include <cstdint>

namespace nfs::streaming {
// At 0x82D83DC0, the game moves an allocation down in the same physical
// pool. Only the original full 256 KiB staging layout has been traced.
// A single point draw consumes one vertex per 64 bytes.
constexpr bool canMoveDirect(uint32_t pool, uint32_t destination, uint32_t source,
                             uint32_t bytes, uint32_t chunk) {
    if (chunk != 0x40000 || !bytes || bytes > 0x100000 ||
        ((pool | destination | source | bytes) & 0xFFF)) return false;
    if (source < destination || source - destination < bytes) return false;

    // Reject wrapped offsets and crossings between the physical memory views.
    // Within a single view both addresses receive the same Xenos adjustment.
    if (pool < 0xA0000000) return false;
    const uint64_t end = uint64_t(pool) + source + bytes;
    const uint64_t limit = pool < 0xC0000000 ? 0xC0000000ull :
                           pool < 0xE0000000 ? 0xE0000000ull : 0xFFD00000ull;
    return end <= limit;
}
}  // namespace nfs::streaming
