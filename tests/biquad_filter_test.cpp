// Compile with C++20 and the game's -ffp-model=strict.
#include "../pc/src/biquad_filter.h"

#include <array>
#include <cassert>
#include <cstdio>
#include <random>

struct FloatReg { double f64; };
union IntReg { std::int64_t s64; std::uint32_t u32; };
struct Registers {
  FloatReg f0, f3, f4, f6, f7, f9, f10, f11, f12, f13;
  IntReg r8, r10, r11;
};

// Reference one sample at a time, retaining the two input and output delays.
static float Step(Registers& c, double sample, unsigned slot) {
  const double x = c.f7.f64, xx = c.f4.f64;
  double sum;
  if (slot == 0) {
    sum = float(sample * c.f12.f64);
    sum = float(std::fma(xx, c.f10.f64, sum));
    sum = float(std::fma(x, c.f11.f64, sum));
  } else if (slot == 1) {
    sum = float(sample * c.f12.f64);
    sum = float(std::fma(x, c.f11.f64, sum));
    sum = float(std::fma(xx, c.f10.f64, sum));
  } else {
    sum = float(x * c.f11.f64);
    sum = float(std::fma(xx, c.f10.f64, sum));
    sum = float(std::fma(sample, c.f12.f64, sum));
  }
  sum = float(sum + c.f9.f64);
  sum = float(-std::fma(c.f6.f64, c.f0.f64, -sum));
  sum = float(-std::fma(c.f3.f64, c.f13.f64, -sum));
  c.f4 = c.f7;
  c.f7.f64 = sample;
  c.f3 = c.f6;
  c.f6.f64 = sum;
  return float(sum);
}

int main() {
  std::mt19937 rng(735);
  auto sample = [&] { return static_cast<std::int32_t>(rng()) / 2147483648.0f; };
  for (unsigned trial = 0; trial < 4096; ++trial) {
    Registers c{};
    for (auto* reg : {&c.f0, &c.f3, &c.f4, &c.f6, &c.f7, &c.f9, &c.f10, &c.f11, &c.f12, &c.f13})
      reg->f64 = sample();
    const unsigned groups = trial % 16 + 1;
    const unsigned out = trial % 3 == 0 ? 150 : 2 + trial % 2;
    c.r8.u32 = 8 + groups * 32;
    c.r10.u32 = 4;
    c.r11.s64 = 8 + out * 4;
    std::array<float, 300> data{};
    for (auto& f : data) f = sample();
    auto expected = data;
    auto ref = c;
    for (unsigned i = 0; i + 1 < groups; ++i) {
      std::array<float, 8> block;
      for (unsigned j = 0; j < 8; ++j) block[j] = expected[2 + 8 * i + j];
      for (unsigned j = 0; j < 8; ++j) expected[out + 8 * i + j] = Step(ref, block[j], j);
    }
    unsigned loads = 0, stores = 0;
    nfs::biquad::FilterPrefix(
        c, [&](unsigned addr) {
          constexpr unsigned order[] = {0, 2, 1, 4, 6, 3, 5, 7};
          assert(addr == 8 + 32 * (loads / 8) + 4 * order[loads % 8]);
          ++loads;
          return data.at(addr / 4);
        },
        [&](unsigned addr, float value) {
          assert(addr == 4 * (out + stores) && loads == (stores / 8 + 1) * 8);
          ++stores;
          data.at(addr / 4) = value;
        });
    assert(loads == (groups - 1) * 8 && stores == loads);
    assert(c.r10.u32 == 4 + loads * 4 && c.r11.s64 == 8 + 4 * (out + stores));
    for (unsigned i = 0; i < data.size(); ++i)
      assert(std::bit_cast<std::uint32_t>(data[i]) == std::bit_cast<std::uint32_t>(expected[i]));
    assert(c.f3.f64 == ref.f3.f64 && c.f6.f64 == ref.f6.f64);
    assert(c.f4.f64 == ref.f4.f64 && c.f7.f64 == ref.f7.f64);
  }
  std::puts("4096 filter prefix comparisons passed");
}
