// Compile for Android ARM64 with -std=c++20 -ffp-model=strict.
#include "../pc/src/block_vectors.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <random>

union alignas(16) V {
  int32_t s32[4];
  float f32[4];
  uint8_t u8[16];
};

int main() {
  std::mt19937 rng(83198108);
  const float edge[] = {-INFINITY, -0x1p31f, -0.5f, -0.0f, NAN, 0x1.fffffep30f, 0x1p31f, INFINITY};
  for (int n = 0; n < 65536; ++n) {
    V a{}, b{}, control{};
    for (int j = 0; j < 4; ++j) {
      a.s32[j] = int32_t(rng());
      b.s32[j] = int32_t(rng());
      control.s32[j] = int32_t(rng());
    }

    for (bool subtract : {false, true}) {
      nfs::BlockVectors block;
      V out = a;
      if (subtract) block.Subtract(out, out, b);
      else block.Add(out, out, b);
      bool clipped = false;
      for (int j = 0; j < 4; ++j) {
        int64_t delta = b.s32[j];
        int64_t sum = a.s32[j] + (subtract ? -delta : delta);
        int64_t expected = std::clamp<int64_t>(sum, INT32_MIN, INT32_MAX);
        clipped |= expected != sum;
        assert(out.s32[j] == expected);
      }
      V zero{};
      block.Add(out, zero, zero);
      assert(block.Saturated() == clipped);
    }

    nfs::BlockVectors block;
    V shift = b, perm = control;
    block.Shift(shift, a, shift);
    block.Permute(perm, a, b, perm);
    for (int j = 0; j < 4; ++j) {
      assert(shift.s32[j] == (a.s32[j] >> (b.s32[j] & 31)));
    }
    for (int j = 0; j < 16; ++j) {
      uint8_t k = control.u8[j];
      assert(perm.u8[j] == ((k & 16) ? b : a).u8[15 - (k & 15)]);
    }
    assert(!block.Saturated());

    if (n < 8) {
      a = {};
      a.f32[n % 4] = edge[n];
    }
    V result = a;
    block.Convert(result, result);
    bool overflow = false;
    for (int j = 0; j < 4; ++j) {
      double input = a.f32[j];
      auto expected = std::isnan(input) ? 0 : int32_t(std::clamp<double>(input, INT32_MIN, INT32_MAX));
      assert(result.s32[j] == expected);
      overflow |= input >= 0x1p31 || input < -0x1p31;
    }
    assert(block.Saturated() == overflow);
  }
  std::puts("65536 block vector cases passed");
}
