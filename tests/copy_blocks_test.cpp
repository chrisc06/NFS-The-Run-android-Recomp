#include "../pc/src/copy_blocks.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <random>

using nfs::copy::CopyPrefix;
using nfs::copy::PrefixBytes;

int main() {
  static_assert(PrefixBytes(0, 0, 255) == 0);
  static_assert(PrefixBytes(0, 16, 256) == 128);
  static_assert(PrefixBytes(16, 16, 512) == 0);
  static_assert(PrefixBytes(0, 8, 512) == 0);
  static_assert(PrefixBytes(0, 0, 383) == 128);
  static_assert(PrefixBytes(0, 0, 384) == 256);
  static_assert(PrefixBytes(0, 0xDFFFFF00, 256) == 128);
  static_assert(PrefixBytes(0, 0xDFFFFF00, 257) == 0);
  static_assert(PrefixBytes(0xFFFFFF00, 0, 257) == 0);
  static_assert(PrefixBytes(0xA0000000, 0xE0000000, 512) == 0);
  static_assert(PrefixBytes(0xE0000000, 0xE0000010, 512) == 384);

  std::mt19937 rng(491);
  alignas(128) std::array<std::uint8_t, 8192> pattern;
  for (auto& byte : pattern) byte = rng();
  for (unsigned i = 0; i < 8192; ++i) {
    const unsigned dst = (rng() % 32) * 128;
    const unsigned src = (rng() % 256) * 16;
    const unsigned size = i % 4096;
    auto expected = pattern;
    auto actual = pattern;
    for (unsigned off = 0; off + 256 <= size; off += 128) {
      if (size - off > 256) std::fill_n(expected.data() + dst + off + 128, 128, 0);
      std::uint8_t regs[8][16];
      for (unsigned v = 0; v < 8; ++v)
        std::reverse_copy(expected.data() + src + off + v * 16,
                          expected.data() + src + off + (v + 1) * 16, regs[v]);
      for (unsigned v = 0; v < 8; ++v)
        std::reverse_copy(regs[v], regs[v] + 16, expected.data() + dst + off + v * 16);
    }
    CopyPrefix(actual.data() + dst, actual.data() + src, PrefixBytes(dst, src, size), size);
    assert(actual == expected);
  }
  std::puts("8192 copy patterns matched, including overlapping ranges and cache line clears");
}
