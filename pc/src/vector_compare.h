#pragma once

#include <arm_neon.h>

namespace nfs::vectors {

// Clang's strict floating-point mode scalarizes the NEON comparisons in
// these loops. Use the instructions directly without relaxing FP elsewhere.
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

inline float32x4_t Min(float32x4_t a, float32x4_t b) {
  // Reverse the comparison, not the selection. Ties still use b.
  return vbslq_f32(Greater(b, a), a, b);
}

inline float32x4_t CmpGt(float32x4_t a, float32x4_t b) {
  return vreinterpretq_f32_u32(Greater(a, b));
}

inline float32x4_t CmpGe(float32x4_t a, float32x4_t b) {
  return vreinterpretq_f32_u32(GreaterEqual(a, b));
}

}  // namespace nfs::vectors
