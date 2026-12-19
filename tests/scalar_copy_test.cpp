#include "../pc/src/scalar_copy.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <random>

using nfs::copy::CanCopyScalar;
using nfs::copy::ScalarPrefix;
using nfs::copy::ScalarSizeCandidate;

union Register {
  std::uint64_t u64;
  std::uint32_t u32;
};

struct Context {
  Register r3, r4, ctr;
};

int main() {
  static_assert(!ScalarSizeCandidate(0));
  static_assert(!ScalarSizeCandidate(31));
  static_assert(ScalarSizeCandidate(32));
  static_assert(ScalarSizeCandidate(127));
  static_assert(!ScalarSizeCandidate(128));
  static_assert(!ScalarSizeCandidate(256));
  static_assert(!ScalarSizeCandidate(511));
  static_assert(ScalarSizeCandidate(512));
  static_assert(!CanCopyScalar(0x10000, 0x30000, 15));
  static_assert(CanCopyScalar(0x10000, 0x10010, 16));
  static_assert(CanCopyScalar(0x10010, 0x10000, 16));
  static_assert(!CanCopyScalar(0x10000, 0x10000, 16));
  static_assert(!CanCopyScalar(0x10000, 0x10010, 17));
  static_assert(!CanCopyScalar(0x10010, 0x10000, 17));
  static_assert(!CanCopyScalar(0xFFFF, 0x10010, 16));
  static_assert(CanCopyScalar(0x3FFFFF00, 0x40000000, 256));
  static_assert(!CanCopyScalar(0x3FFFFF00, 0x40001000, 257));
  static_assert(CanCopyScalar(0x7EFFFF00, 0x30000, 256));
  static_assert(!CanCopyScalar(0x7EFFFF00, 0x30000, 257));
  static_assert(!CanCopyScalar(0x10000, 0x7F000000, 128));
  static_assert(!CanCopyScalar(0x80000000, 0x90000000, 128));
  static_assert(!CanCopyScalar(0xA0000000, 0xC0000000, 128));
  static_assert(!CanCopyScalar(0xE0000000, 0x10000, 128));
  static_assert(!CanCopyScalar(0x10000, 0x30000, 0xFFFFFFFF));
  static_assert(!CanCopyScalar(0xFFFFFF80, 0x10000, 256));

  std::mt19937 random(83606);
  std::array<std::uint8_t, 9000> input{};
  for (auto& byte : input) byte = static_cast<std::uint8_t>(random());
  for (unsigned width : {1u, 4u, 8u}) {
    for (unsigned group : {width, 128u}) {
      for (unsigned n = 0; n <= 4096 / group; ++n) {
        constexpr unsigned dst = 128;
        const unsigned src = 4608 + (width == 8 ? 0 : width);
        auto actual = input;
        auto expected = input;
        Context ctx{{0x1234000000000000ull + dst - width},
                    {0xABCD000000000000ull + src - width}, {n}};
        ScalarPrefix(ctx, width, group, [&](unsigned addr) { return actual.data() + addr; });
        const unsigned bytes = n > 1 && (n - 1) * group >= 16 ? (n - 1) * group : 0;
        std::copy_n(input.begin() + src, bytes, expected.begin() + dst);
        assert(actual == expected);
        assert(ctx.r3.u64 == 0x1234000000000000ull + dst - width + bytes);
        assert(ctx.r4.u64 == 0xABCD000000000000ull + src - width + bytes);
        assert(ctx.ctr.u64 == (bytes ? 1 : n));
      }
    }
  }
  std::puts("Scalar copy guards, prefix bytes, final iteration and register updates passed.");
}
