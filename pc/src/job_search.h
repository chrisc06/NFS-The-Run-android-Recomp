#pragma once

#include <cstdint>

namespace nfs::jobs {

// Only the observed layout is eligible. The first 256 slots form 128 pairs.
// Each of the next 16 blocks starts with a pair and spans 16 slots.
constexpr bool CanSearch(std::uint32_t table, std::uint32_t slots, std::uint32_t blocks) {
  return table && !(table & 15) && slots == 256 && blocks == 16 &&
         (table <= 0xDFFFF000u || (table >= 0xE0000000u && table <= 0xFFFFF000u));
}

// Match the guest's single aligned vector read of a pair. Keep the table in
// memory order. On little-endian hosts the job pointer occupies the low word
// and the worker mask is the next byte. Only eligible priorities need swapping.
using Pair = std::uint64_t __attribute__((vector_size(16), may_alias));

inline std::uint32_t Search(const volatile std::uint8_t* table, std::uint8_t mask) {
  std::uint32_t priority[2] = {UINT32_MAX, UINT32_MAX};
  std::uint32_t index[2] = {UINT32_MAX, UINT32_MAX};
  const auto* pairs = reinterpret_cast<const volatile Pair*>(table);
  for (unsigned group = 0; group < 2; ++group) {
    const unsigned step = group ? 16 : 2;
    const unsigned end = group ? 512 : 256;
    for (unsigned i = group ? 256 : 0; i < end; i += step) {
      const Pair pair = pairs[i / 2];
      for (unsigned lane = 0; lane < 2; ++lane) {
        const auto job = pair[lane];
        if (!static_cast<std::uint32_t>(job) || !((job >> 32) & mask)) continue;
        const auto rank = __builtin_bswap32(static_cast<std::uint32_t>(job >> 32)) & 0xFFFFFFu;
        if (rank < priority[lane]) {
          priority[lane] = rank;
          index[lane] = i + lane;
        }
      }
    }
  }
  // Each lane keeps its first minimum. On equal ranks the odd lane wins.
  return priority[0] < priority[1] ? index[0] : index[1];
}

}  // namespace nfs::jobs
