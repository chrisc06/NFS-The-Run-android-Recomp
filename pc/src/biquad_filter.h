#pragma once

#include <bit>
#include <cmath>
#include <cstdint>

namespace nfs::biquad {

// Process all but the last group of eight at 82CB4B90. The generated
// tail writes the complete register state, including scratch registers.
// Keep the original double FMAs and every rounding back to single precision.
// Input and output may overlap. Read each block completely before storing it.
template <class C, class Load, class Store>
inline void FilterPrefix(C& c, Load load, Store store) {
  const double a = c.f0.f64, b = c.f13.f64;
  const double p = c.f12.f64, q = c.f11.f64, r = c.f10.f64;
  const double bias = c.f9.f64;
  double x1 = c.f7.f64, x2 = c.f4.f64;
  double y1 = c.f6.f64, y2 = c.f3.f64;
  std::uint32_t in = c.r10.u32 + 4, out = c.r11.u32 - 8;
  const auto left = c.r8.u32 - in;
  if (left <= 32 || (left & 31)) return;
  for (auto bytes = left; bytes > 32; bytes -= 32, in += 32, out += 32) {
    // Preserve the guest's volatile load order.
    double x[10] = {x2, x1};
    x[2] = load(in);
    x[4] = load(in + 8);
    x[3] = load(in + 4);
    x[6] = load(in + 16);
    x[8] = load(in + 24);
    x[5] = load(in + 12);
    x[7] = load(in + 20);
    x[9] = load(in + 28);
    double v[8];
    // The guest unrolls the filter. Its first two products use a
    // different rounding order from the remaining six.
    v[0] = float(std::fma(x[0], r, double(float(x[2] * p))));
    v[0] = float(std::fma(x[1], q, v[0]));
    v[1] = float(std::fma(x[2], q, double(float(x[3] * p))));
    v[1] = float(std::fma(x[1], r, v[1]));
    for (unsigned i = 2; i < 8; ++i) {
      double t = float(std::fma(x[i], r, double(float(x[i + 1] * q))));
      v[i] = float(std::fma(x[i + 2], p, t));
    }
    for (unsigned i = 0; i < 8; ++i) {
      double t = float(v[i] + bias);
      t = float(-std::fma(y1, a, -t));
      float y = float(-std::fma(y2, b, -t));
      y2 = y1;
      y1 = y;
      store(out + i * 4, y);
    }
    x1 = x[9];
    x2 = x[8];
  }
  c.f7.f64 = x1;
  c.f4.f64 = x2;
  c.f6.f64 = y1;
  c.f3.f64 = y2;
  c.r10.u32 = in - 4;
  c.r11.s64 += left - 32;
}

}  // namespace nfs::biquad
