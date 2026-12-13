#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/float_constants.h"

#include <array>
#include <cassert>
#include <random>

int main() {
  std::mt19937_64 random(1234);
  std::array<std::uint32_t, 2 * 256 * 4> registers;
  for (auto& value : registers) value = static_cast<std::uint32_t>(random());

  auto check = [&](const std::uint64_t (&used)[4]) {
    for (unsigned base : {0u, 1024u}) {
      std::array<std::uint8_t, 4096 + 32> expected;
      expected.fill(0xCD);
      auto actual = expected;
      const auto* bank = registers.data() + base;
      unsigned count = 0;
      for (unsigned i = 0; i < 256; ++i) {
        if (used[i / 64] & (UINT64_C(1) << (i % 64))) {
          std::memcpy(expected.data() + 16 + count * 16, bank + i * 4, 16);
          ++count;
        }
      }
      rex::gpu::vulkan::PackFloatConstants(actual.data() + 16, bank, used, count);
      assert(actual == expected);
    }
  };

  check({0, 0, 0, 0});
  check({UINT64_MAX, UINT64_MAX, UINT64_MAX, UINT64_MAX});
  for (unsigned i = 0; i < 256; ++i) {
    std::uint64_t single[4] = {};
    single[i / 64] = UINT64_C(1) << (i % 64);
    check(single);
    for (auto& bits : single) bits = ~bits;
    check(single);
  }
  for (unsigned i = 0; i < 8192; ++i) {
    check({random(), random(), random(), random()});
  }
}
