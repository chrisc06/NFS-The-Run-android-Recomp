// Compile for AArch64 with Clang and -ffp-model=strict.
#include "../pc/src/vector_compare.h"

namespace {
constexpr uint32_t values[] = {
    0,          0x80000000, 1,          0x80000001, 0x007FFFFF, 0x80800000,
    0x3F800000, 0xBF800000, 0x7F7FFFFF, 0xFF7FFFFF, 0x7F800000, 0xFF800000,
    0x7FCABCDE, 0xFF800001, 0x7F800001, 0xFFC12345,
};

float32x4_t Load(unsigned start) {
  uint32_t bits[4];
  for (unsigned lane = 0; lane < 4; ++lane) bits[lane] = values[(start + lane) % 16];
  return vreinterpretq_f32_u32(vld1q_u32(bits));
}
}  // namespace

int main() {
  using namespace nfs::vectors;
  for (unsigned i = 0; i < 16; ++i) {
    for (unsigned j = 0; j < 16; ++j) {
      auto a = Load(i), b = Load(j);
      uint32_t lo[4], hi[4], gt[4], ge[4];
      vst1q_u32(lo, vreinterpretq_u32_f32(Min(a, b)));
      vst1q_u32(hi, vreinterpretq_u32_f32(Max(a, b)));
      vst1q_u32(gt, vreinterpretq_u32_f32(CmpGt(a, b)));
      vst1q_u32(ge, vreinterpretq_u32_f32(CmpGe(a, b)));
      for (unsigned lane = 0; lane < 4; ++lane) {
        const auto x = values[(i + lane) % 16], y = values[(j + lane) % 16];
        const float u = __builtin_bit_cast(float, x), v = __builtin_bit_cast(float, y);
        if (lo[lane] != (u < v ? x : y)) return 1;
        if (hi[lane] != (u > v ? x : y)) return 2;
        if (gt[lane] != (u > v ? UINT32_MAX : 0)) return 3;
        if (ge[lane] != (u >= v ? UINT32_MAX : 0)) return 4;
      }
    }
  }
  return 0;
}
