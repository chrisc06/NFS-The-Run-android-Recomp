#pragma once

#include <arm_neon.h>

namespace nfs::visibility {

// Clang's strict floating-point mode scalarizes the NEON comparisons in
// this loop. Use the instructions directly without relaxing FP elsewhere.
inline uint32x4_t Greater(float32x4_t a, float32x4_t b) {
  uint32x4_t result;
  asm("fcmgt %0.4s, %1.4s, %2.4s" : "=w"(result) : "w"(a), "w"(b));
  return result;
}

inline uint32x4_t GreaterEqual(float32x4_t a, float32x4_t b) {
  uint32x4_t result;
  asm("fcmge %0.4s, %1.4s, %2.4s" : "=w"(result) : "w"(a), "w"(b));
  return result;
}

inline float32x4_t Max(float32x4_t a, float32x4_t b) {
  // The generated MAXPS picks b for a tie or unordered comparison.
  return vbslq_f32(Greater(a, b), a, b);
}

// 831C3D3C through 831C3D54. Preserve the intermediate register results
// as well as the two bits tested by the visibility branch.
template <class Context>
inline void CheckPlanes(Context& ctx) {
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
  vst1q_u32(ctx.v8.u32, vorrq_u32(high, low));
}

}  // namespace nfs::visibility
