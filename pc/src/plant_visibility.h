#pragma once

#include "vector_compare.h"

namespace nfs::visibility {

// The 16 KiB build changes the guest mapping at 0xE0000000. Keep
// the two original aligned loads for records that straddle that split
// or wrap at the end of guest memory.
template <unsigned Bytes>
inline bool Contiguous(uint32_t address) {
  static_assert(Bytes == 8 || Bytes == 16);
  return address <= 0xE0000000u - Bytes ||
         (address >= 0xE0000000u && address <= UINT32_MAX - (Bytes - 1));
}

// The visibility loop consumes four big-endian packed components in
// reverse lane order. Its zero-exponent inputs become signed zero and
// exponent 31 stays finite, so an IEEE half conversion would change them.
inline uint32x4_t LoadPacked(const uint8_t* src) {
  const auto bits = vreinterpret_u16_u8(vrev64_u8(vld1_u8(src)));
  const auto magnitude = vand_u16(bits, vdup_n_u16(0x7fff));
  const auto normal = vcgeq_u32(vmovl_u16(magnitude), vdupq_n_u32(0x400));
  const auto biased = vaddq_u32(vshll_n_u16(magnitude, 13), vdupq_n_u32(0x38000000));
  const auto sign = vshlq_n_u32(vmovl_u16(bits), 16);
  return vorrq_u32(vandq_u32(sign, vdupq_n_u32(0x80000000)), vandq_u32(normal, biased));
}

using vectors::Greater;
using vectors::GreaterEqual;
using vectors::Max;

// For compact records, only the translation column of the transformed
// matrix is needed for the distance test. Pack the four rows into lanes.
// The full transform uses separate multiplies and adds, including w.
struct CompactDistance {
  float32x4_t x, y, z, offset, camera, limit;

  template <class Context>
  explicit CompactDistance(const Context& c) {
    x = {c.v112.f32[0], c.v116.f32[0], c.v120.f32[0], c.v124.f32[0]};
    y = {c.v111.f32[0], c.v115.f32[0], c.v119.f32[0], c.v123.f32[0]};
    z = {c.v110.f32[0], c.v114.f32[0], c.v118.f32[0], c.v122.f32[0]};
    offset = {c.v109.f32[0], c.v113.f32[0], c.v117.f32[0], c.v121.f32[0]};
    offset = vmulq_n_f32(offset, c.v126.f32[0]);
    camera = vld1q_f32(c.v107.f32);
    limit = vld1q_f32(c.v108.f32);
  }

  float32x4_t Squared(const uint8_t* src) const {
#pragma clang fp contract(off)
    const auto p = vreinterpretq_f32_u32(LoadPacked(src));
    auto t = vmulq_laneq_f32(x, p, 3);
    t = vaddq_f32(vmulq_laneq_f32(y, p, 2), t);
    t = vaddq_f32(vmulq_laneq_f32(z, p, 1), t);
    auto delta = vsubq_f32(vaddq_f32(offset, t), camera);
    // DPPS 0xEF discards lane zero before the pairwise reduction.
    auto squares = vsetq_lane_f32(0, vmulq_f32(delta, delta), 0);
    return vdupq_n_f32(vaddvq_f32(squares));
  }

  bool Reject(const uint8_t* src) const {
    return vminvq_u32(Greater(Squared(src), limit)) != 0;
  }
};

// vcmpgtfp produces either all ones or zero per lane. CR6 only needs
// all/none, so there is no need to build the four-bit SSE movemask.
template <class CR>
inline uint32x4_t CompareDistance(float32x4_t distance, float32x4_t limit, CR& cr) {
  const auto mask = Greater(distance, limit);
  cr.lt = vminvq_u32(mask) != 0;
  cr.eq = vmaxvq_u32(mask) == 0;
  cr.gt = cr.so = 0;
  return mask;
}

// Pair adjacent projections so six four-lane dot products need five pairwise
// adds. Keep the same (x+y)+(z+w) order and every guest register result.
template <class Context>
inline void ProjectPlanes(Context& ctx) {
  const auto point = vld1q_f32(ctx.v8.f32);
  const auto pair = [point](const auto& a, const auto& b) {
    return vpaddq_f32(vmulq_f32(vld1q_f32(a.f32), point),
                      vmulq_f32(vld1q_f32(b.f32), point));
  };
  const auto xy = pair(ctx.v7, ctx.v3);
  const auto zw = pair(ctx.v2, ctx.v4);
  const auto last = pair(ctx.v31, ctx.v1);
  const auto first_four = vpaddq_f32(xy, zw);
  const auto final_two = vpaddq_f32(last, last);
  vst1q_f32(ctx.v7.f32, vdupq_laneq_f32(first_four, 0));
  vst1q_f32(ctx.v3.f32, vdupq_laneq_f32(first_four, 1));
  vst1q_f32(ctx.v2.f32, vdupq_laneq_f32(first_four, 2));
  vst1q_f32(ctx.v4.f32, vdupq_laneq_f32(first_four, 3));
  vst1q_f32(ctx.v31.f32, vdupq_laneq_f32(final_two, 0));
  vst1q_f32(ctx.v8.f32, vdupq_laneq_f32(final_two, 1));
}

// 831C3D3C through 831C3D54. Preserve the intermediate register results
// as well as the two bits tested by the visibility branch.
template <class Context>
inline uint32_t CheckPlanes(Context& ctx) {
  auto a = Max(vld1q_f32(ctx.v7.f32), vld1q_f32(ctx.v3.f32));
  auto b = Max(vld1q_f32(ctx.v2.f32), vld1q_f32(ctx.v4.f32));
  auto c = Max(vld1q_f32(ctx.v31.f32), vld1q_f32(ctx.v8.f32));
  auto ab = Max(a, b);
  auto value = Max(ab, c);
  auto limit = vld1q_f32(ctx.v6.f32);
  // vcmpbfp followed by vsrw with a constant shift of (-2 & 31).
  auto high = vbicq_u32(vdupq_n_u32(2), GreaterEqual(limit, value));
  auto low = vbicq_u32(vdupq_n_u32(1), GreaterEqual(value, vnegq_f32(limit)));
  vst1q_f32(ctx.v7.f32, ab);
  vst1q_f32(ctx.v4.f32, b);
  const auto result = vorrq_u32(high, low);
  vst1q_u32(ctx.v8.u32, result);
  // stvewx selects lane 3 at the aligned stack slot r1 + 112.
  return vgetq_lane_u32(result, 3);
}

}  // namespace nfs::visibility
