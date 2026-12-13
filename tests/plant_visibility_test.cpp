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

static void CheckPacked() {
  using nfs::visibility::Contiguous;
  assert(Contiguous<8>(0xdffffff8u) && !Contiguous<8>(0xdffffff9u));
  assert(Contiguous<16>(0xdffffff0u) && !Contiguous<16>(0xdffffff1u));
  assert(Contiguous<16>(0xe0000000u) && Contiguous<8>(0));
  assert(Contiguous<8>(0xfffffff8u) && !Contiguous<8>(0xfffffff9u));
  assert(Contiguous<16>(0xfffffff0u) && !Contiguous<16>(0xfffffff1u));
  alignas(16) std::uint8_t bytes[24]{};
  for (unsigned offset = 0; offset < 16; ++offset) {
    for (unsigned i = 0; i < 65536; ++i) {
      std::uint32_t expected[4], actual[4];
      for (unsigned j = 0; j < 4; ++j) {
        const unsigned bits = (i + 12347 * j) & 0xffff;
        bytes[offset + 2 * j] = static_cast<std::uint8_t>(bits >> 8);
        bytes[offset + 2 * j + 1] = static_cast<std::uint8_t>(bits);
        const unsigned exponent = (bits >> 10) & 31;
        const unsigned sign = (bits & 0x8000) << 16;
        const unsigned mantissa = (bits & 1023) << 13;
        const unsigned value = exponent ? ((exponent + 112) << 23) | mantissa : 0;
        expected[3 - j] = sign | value;
      }
      vst1q_u32(actual, nfs::visibility::LoadPacked(bytes + offset));
      assert(std::memcmp(expected, actual, sizeof(actual)) == 0);
    }
  }
  std::puts("65536 packed values in all lanes at 16 alignments passed");
}

struct Flags {
  unsigned lt, gt, eq, so;
};

static void CheckMasks() {
  for (unsigned bits = 0; bits < 16; ++bits) {
    Vector distance{};
    for (unsigned j = 0; j < 4; ++j) distance.f32[j] = (bits >> j) & 1;
    Flags flags{2, 2, 2, 2};
    const auto mask = nfs::visibility::CompareDistance(
        vld1q_f32(distance.f32), vdupq_n_f32(0.5f), flags);
    Vector result;
    vst1q_u32(result.u32, mask);
    for (unsigned j = 0; j < 4; ++j)
      assert(result.u32[j] == ((bits & (1u << j)) ? ~0u : 0u));
    assert(flags.lt == (bits == 15) && flags.eq == (bits == 0));
    assert(flags.gt == 0 && flags.so == 0);
  }
}

int main() {
  CheckMasks();
  CheckPacked();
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
    const auto word = nfs::visibility::CheckPlanes(r);
    assert(word == expected.v8.u32[3]);
    assert(std::memcmp(&expected, &r, sizeof(r)) == 0);
  }
  std::puts("262144 visibility checks passed");
}
