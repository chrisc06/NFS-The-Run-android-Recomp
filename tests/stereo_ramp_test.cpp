#include "../pc/src/stereo_ramp.h"

#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <random>

using nfs::mix::StereoPrefix;

static float Read(const std::uint8_t* p) {
  std::uint32_t bits;
  std::memcpy(&bits, p, 4);
  return __builtin_bit_cast(float, __builtin_bswap32(bits));
}

static void Write(std::uint8_t* p, float value) {
  const auto bits = __builtin_bswap32(__builtin_bit_cast(std::uint32_t, value));
  std::memcpy(p, &bits, 4);
}

using Lanes = std::array<float, 4>;

template <bool Add>
void Check(std::mt19937& rng) {
#pragma clang fp contract(off)
  std::uniform_real_distribution<float> sample(-2.0f, 2.0f);
  for (int i = 0; i < 2048; ++i) {
    std::array<std::uint8_t, 4096> expected{};
    for (unsigned j = 0; j < expected.size(); j += 4) Write(&expected[j], sample(rng));
    auto actual = expected;
    unsigned src = (rng() % 256) * 4;
    unsigned dst = (rng() % 128) * 16;
    unsigned groups = StereoPrefix(dst, src, 2 + rng() % 63);
    assert(groups);
    Lanes a, b, step;
    for (auto* v : {&a, &b, &step}) {
      for (float& x : *v) x = sample(rng);
    }
    auto x = a, y = b;
    nfs::mix::StereoRamp<Add>(&actual[dst], &actual[src], groups, x.data(), y.data(), step.data());
    for (unsigned k = 0; k < groups; ++k) {
      // Read both output vectors before either store, including overlapping buffers.
      float out[8];
      for (unsigned j = 0; j < 8; ++j) {
        float value = Read(&expected[src + (j / 2) * 4]);
        out[j] = value * (j < 4 ? a : b)[3 - j % 4];
        if (Add) out[j] += Read(&expected[dst + j * 4]);
      }
      for (unsigned j = 0; j < 8; ++j) Write(&expected[dst + j * 4], out[j]);
      for (unsigned j = 0; j < 4; ++j) {
        a[j] += step[j];
        b[j] = (Add ? b[j] : a[j]) + step[j];
      }
      src += 16;
      dst += 32;
    }
    assert(actual == expected);
    assert(std::memcmp(x.data(), a.data(), 16) == 0);
    assert(std::memcmp(y.data(), b.data(), 16) == 0);
  }
}

int main() {
  static_assert(StereoPrefix(0, 0, 0) == 0 && StereoPrefix(0, 0, 1) == 0);
  static_assert(StereoPrefix(0, 4, 3) == 2 && StereoPrefix(8, 4, 3) == 0);
  static_assert(StereoPrefix(0, 1, 2) == 0 && StereoPrefix(0, 0, UINT32_MAX) == 0);
  static_assert(StereoPrefix(0xDFFFFFC0, 0xFFFFFFE0, 2) == 1);
  static_assert(StereoPrefix(0xDFFFFFD0, 0, 2) == 0);
  static_assert(StereoPrefix(0, 0xDFFFFFF0, 2) == 0);
  static_assert(StereoPrefix(0xFFFFFFE0, 0, 2) == 0);
  std::mt19937 rng(82);
  Check<true>(rng);
  Check<false>(rng);
  std::puts("4096 stereo ramps passed");
}
