#pragma once

#include <arm_neon.h>
#include <cstdint>

namespace nfs {

// Each transform is a single straight-line block with no saturation flag reads or calls.
// Keep the sticky saturation bit in vector lanes until the block exits.
class BlockVectors {
 public:
  template <typename V>
  void Add(V& dst, const V& a, const V& b) {
    auto x = vld1q_s32(a.s32), y = vld1q_s32(b.s32);
    auto result = vqaddq_s32(x, y);
    Observe(result, vaddq_s32(x, y));
    vst1q_s32(dst.s32, result);
  }

  template <typename V>
  void Subtract(V& dst, const V& a, const V& b) {
    auto x = vld1q_s32(a.s32), y = vld1q_s32(b.s32);
    auto result = vqsubq_s32(x, y);
    Observe(result, vsubq_s32(x, y));
    vst1q_s32(dst.s32, result);
  }

  template <typename V>
  void Convert(V& dst, const V& a) {
    // Scale zero only. FCVTZS truncates toward zero, clamps overflow and maps
    // NaN to zero. NaN also fails both comparisons, as in the guest helper.
    auto x = vld1q_f32(a.f32);
    auto overflow = vorrq_u32(vcgeq_f32(x, vdupq_n_f32(0x1p31f)),
                              vcltq_f32(x, vdupq_n_f32(-0x1p31f)));
    clipped_ = vorrq_u32(clipped_, overflow);
    vst1q_s32(dst.s32, vcvtq_s32_f32(x));
  }

  template <typename V>
  void Shift(V& dst, const V& a, const V& b) {
    auto count = vandq_s32(vld1q_s32(b.s32), vdupq_n_s32(31));
    vst1q_s32(dst.s32, vshlq_s32(vld1q_s32(a.s32), vnegq_s32(count)));
  }

  template <typename V>
  void Permute(V& dst, const V& a, const V& b, const V& control) {
    // Bit 4 selects the input. Reverse the low nibble for the guest byte order.
    uint8x16x2_t table = {{vld1q_u8(a.u8), vld1q_u8(b.u8)}};
    auto index = vandq_u8(vld1q_u8(control.u8), vdupq_n_u8(31));
    vst1q_u8(dst.u8, vqtbl2q_u8(table, veorq_u8(index, vdupq_n_u8(15))));
  }

  bool Saturated() const { return vmaxvq_u32(clipped_) != 0; }

 private:
  void Observe(int32x4_t saturated, int32x4_t wrapped) {
    auto changed = vreinterpretq_u32_s32(veorq_s32(saturated, wrapped));
    clipped_ = vorrq_u32(clipped_, changed);
  }

  uint32x4_t clipped_ = vdupq_n_u32(0);
};

}  // namespace nfs
