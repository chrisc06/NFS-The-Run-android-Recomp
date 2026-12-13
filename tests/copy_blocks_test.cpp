#include "../pc/src/copy_blocks.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <random>

using nfs::copy::BlockBytes;
using nfs::copy::CopyPrefix;

#if defined(__aarch64__)
struct Vector {
  std::uint8_t u8[16];
};
struct Context {
  Vector v61, v60, v59, v58, v57, v56, v55, v54;
};
#endif

int main() {
  static_assert(BlockBytes(0, 0, 127) == 0);
  static_assert(BlockBytes(0, 0, 128) == 128);
  static_assert(BlockBytes(0, 0, 255) == 128);
  static_assert(BlockBytes(0, 16, 256) == 256);
  static_assert(BlockBytes(16, 16, 512) == 0);
  static_assert(BlockBytes(0, 8, 512) == 0);
  static_assert(BlockBytes(0, 0, 383) == 256);
  static_assert(BlockBytes(0, 0, 384) == 384);
  static_assert(BlockBytes(0, 0xDFFFFF00, 256) == 256);
  static_assert(BlockBytes(0, 0xDFFFFF00, 257) == 0);
  static_assert(BlockBytes(0xFFFFFF00, 0, 257) == 0);
  static_assert(BlockBytes(0xA0000000, 0xE0000000, 512) == 0);
  static_assert(BlockBytes(0xE0000000, 0xE0000010, 512) == 512);

  std::mt19937 rng(491);
  alignas(128) std::array<std::uint8_t, 8192> pattern;
  for (auto& byte : pattern) byte = rng();
  for (unsigned i = 0; i < 8192; ++i) {
    const unsigned dst = (rng() % 32) * 128;
    const unsigned src = (rng() % 256) * 16;
    const unsigned size = 128 + i % (4096 - 128 + 1);
    auto expected = pattern;
    auto actual = pattern;
    const unsigned bytes = BlockBytes(dst, src, size);
    assert(bytes == (size & ~127u));
    const unsigned prefix = bytes - 128;
    CopyPrefix(actual.data() + dst, actual.data() + src, prefix, size);
    std::uint8_t regs[8][16];
    for (unsigned off = 0; off < bytes; off += 128) {
      if (off == prefix) assert(actual == expected);
      if (size - off > 256) std::fill_n(expected.data() + dst + off + 128, 128, 0);
      for (unsigned v = 0; v < 8; ++v)
        std::reverse_copy(expected.data() + src + off + v * 16,
                          expected.data() + src + off + (v + 1) * 16, regs[v]);
      for (unsigned v = 0; v < 8; ++v)
        std::reverse_copy(regs[v], regs[v] + 16, expected.data() + dst + off + v * 16);
    }
#if defined(__aarch64__)
    Context ctx{};
    nfs::copy::LastBlock(ctx, actual.data() + dst + prefix, actual.data() + src + prefix);
    const Vector* vectors[]{&ctx.v61, &ctx.v60, &ctx.v59, &ctx.v58,
                            &ctx.v57, &ctx.v56, &ctx.v55, &ctx.v54};
    for (unsigned v = 0; v < 8; ++v)
      assert(std::equal(regs[v], regs[v] + 16, vectors[v]->u8));
    assert(actual == expected);
#endif
  }
  std::puts("8192 copy patterns matched, including overlapping ranges and cache line clears");
}
