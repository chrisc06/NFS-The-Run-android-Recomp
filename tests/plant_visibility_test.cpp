// Run on Android ARM64 with the game's -ffp-model=strict.
#include "../pc/src/plant_visibility.h"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>

union alignas(16) Vector {
  float f32[4];
  std::uint32_t u32[4];
};

struct Registers {
  Vector v2, v3, v4, v6, v7, v8, v31;
};

static float Max(float a, float b) { return a > b ? a : b; }

int main() {
  constexpr std::uint32_t edges[] = {
      0, 0x80000000, 1, 0x80000001, 0x7f800000, 0xff800000,
      0x7fc08000, 0xffc00110, 0x7f800001, 0x3f800000, 0xbf800000};
  std::mt19937 rng(914);
  for (int i = 0; i < 262144; ++i) {
    Registers r;
    for (Vector* v : {&r.v2, &r.v3, &r.v4, &r.v6, &r.v7, &r.v8, &r.v31}) {
      for (auto& x : v->u32) x = i < 65536 ? edges[rng() % 11] : rng();
    }
    Registers expected = r;
    Vector mask;
    vst1q_u32(mask.u32, nfs::visibility::Greater(vld1q_f32(r.v2.f32), vld1q_f32(r.v3.f32)));
    for (int j = 0; j < 4; ++j) {
      assert(mask.u32[j] == (r.v2.f32[j] > r.v3.f32[j] ? 0xffffffffu : 0u));
      float a = Max(r.v7.f32[j], r.v3.f32[j]);
      float b = Max(r.v2.f32[j], r.v4.f32[j]);
      float c = Max(r.v31.f32[j], r.v8.f32[j]);
      float value = Max(Max(a, b), c);
      float limit = r.v6.f32[j];
      expected.v4.f32[j] = b;
      expected.v7.f32[j] = Max(a, b);
      expected.v8.u32[j] = (value <= limit ? 0u : 2u) | (value >= -limit ? 0u : 1u);
    }
    nfs::visibility::CheckPlanes(r);
    assert(std::memcmp(&expected, &r, sizeof(r)) == 0);
  }
  std::puts("262144 visibility checks passed");
}
