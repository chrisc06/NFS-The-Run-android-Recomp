#include "../pc/src/mix_blocks.h"

#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <random>

using nfs::mix::FiniteScale;
using nfs::mix::MixPrefix;
using nfs::mix::PrefixBytes;

// Scalar reference for the guest's big-endian float words.
static float LoadWord(const std::uint8_t* src) {
  std::uint32_t bits;
  std::memcpy(&bits, src, 4);
  return __builtin_bit_cast(float, __builtin_bswap32(bits));
}

static void StoreWord(std::uint8_t* dst, float value) {
  const auto bits = __builtin_bswap32(__builtin_bit_cast(std::uint32_t, value));
  std::memcpy(dst, &bits, 4);
}

int main() {
  static_assert(PrefixBytes(0, 256, 256) == 0);
  static_assert(PrefixBytes(128, 256, 384) == 0);
  static_assert(PrefixBytes(256, 128, 384) == 128);
  static_assert(PrefixBytes(1, 128, 384) == 0);
  static_assert(PrefixBytes(0, 132, 388) == 0);
  static_assert(PrefixBytes(0, 128, 392) == 0);
  static_assert(PrefixBytes(0, 0xFFFFFF80, 128) == 0);
  static_assert(PrefixBytes(0, 0xDFFFFF80, 0xE0000100) == 0);
  static_assert(PrefixBytes(0xDFFFFF80, 0, 384) == 0);
  static_assert(PrefixBytes(0xFFFFFF80, 0, 384) == 0);
  static_assert(PrefixBytes(0xDFFFFF80, 0, 256) == 128);
  static_assert(PrefixBytes(0xE0000000, 0, 384) == 256);
  assert(!FiniteScale(__builtin_bit_cast(float, 0x7FC12345u)));
  assert(!FiniteScale(__builtin_bit_cast(float, 0xFF800000u)));
  assert(FiniteScale(-0.0f));

  std::mt19937 rng(481);
  std::uniform_real_distribution<float> sample(-4, 4);
  alignas(128) std::array<std::uint8_t, 4096> expected{};
  for (int i = 0; i < 4096; ++i) {
    for (unsigned j = 0; j < expected.size(); j += 4) StoreWord(expected.data() + j, sample(rng));
    const auto src = 128u * (rng() % 16);
    const auto dst = 128u * (rng() % 16);
    const auto end = src + 256u * (1 + rng() % 8);
    const auto bytes = PrefixBytes(dst, src, end);
    const float scale = sample(rng);
    alignas(128) auto actual = expected;
    for (unsigned j = 0; j < bytes; j += 4) {
      auto* out = expected.data() + dst + j;
      const volatile float product = scale * LoadWord(expected.data() + src + j);
      StoreWord(out, product + LoadWord(out));
    }
    MixPrefix(actual.data() + dst, actual.data() + src, bytes, scale);
    assert(actual == expected);
  }
  std::puts("4096 mix buffers matched, including overlap and untouched tails");
}
