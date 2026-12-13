#pragma once

#include <cstdint>

#if defined(__aarch64__)
#include <arm_neon.h>
#endif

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
#if defined(__aarch64__)
  // Compare two pairs at once. The low byte records the pair's position
  // (0..143) so equal priorities keep the first job within each lane.
  const auto* pairs = reinterpret_cast<const volatile Pair*>(table);
  const auto workers = vdupq_n_u32(mask);
  auto best = vdupq_n_u32(UINT32_MAX);
  uint32x4_t order = {0, 0, 1, 1};
  for (unsigned group = 0; group < 2; ++group) {
    const unsigned step = group ? 8 : 1;
    const unsigned end = group ? 256 : 128;
    for (unsigned i = group ? 128 : 0; i < end; i += 2 * step) {
      const auto a = vreinterpretq_u32_u64(pairs[i]);
      const auto b = vreinterpretq_u32_u64(pairs[i + step]);
      const auto jobs = vuzp1q_u32(a, b);
      const auto info = vuzp2q_u32(a, b);
      const auto valid = vbicq_u32(vtstq_u32(info, workers), vceqzq_u32(jobs));
      const auto rank = vreinterpretq_u32_u8(vrev32q_u8(vreinterpretq_u8_u32(info)));
      const auto key = vorrq_u32(vshlq_n_u32(rank, 8), order);
      best = vminq_u32(best, vornq_u32(key, valid));
      order = vaddq_u32(order, vdupq_n_u32(2));
    }
  }
  const auto lanes = vmin_u32(vget_low_u32(best), vget_high_u32(best));
  const auto even = vget_lane_u32(lanes, 0);
  const auto odd = vget_lane_u32(lanes, 1);
  // Compare only ranks here. A tie across lanes always goes to the odd job.
  const unsigned lane = odd != UINT32_MAX && (odd >> 8) <= (even >> 8);
  const auto key = lane ? odd : even;
  if (key == UINT32_MAX) return UINT32_MAX;
  const auto pos = key & 255;
  return (pos < 128 ? pos * 2 : 256 + (pos - 128) * 16) + lane;
#else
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
#endif
}

}  // namespace nfs::jobs
