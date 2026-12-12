// Standalone C++17 regression tests for the Android depth clear shortcut.
#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/depth_tile_clear.h"

#include <cassert>
#include <cstdio>
#include <limits>
#include <random>

using rex::gpu::vulkan::DepthTileClear;

int main() {
  DepthTileClear c{};
  float rect[9] = {0, 0, 0, 480, 0, 0, 480, 264, 0};
  auto decode = [&](unsigned control = 0x8701) {
    return DepthTileClear::Decode(rect, 480, 480, 8192, control, true, c);
  };
  assert(decode() && c.stencil_only && c.pitch == 12 && c.width == 12 && c.height == 33);
  assert(decode(0x8777) && !c.stencil_only && c.depth == 0);
  assert(!decode(0x8776));
  assert(!DepthTileClear::Decode(rect, 480, 479, 8192, 0x8777, true, c));
  assert(!DepthTileClear::Decode(rect, 480, 480, 263, 0x8777, true, c));
  for (auto& f : rect) {
    const float value = f;
    f += .5f;
    assert(!decode());
    f = std::numeric_limits<float>::quiet_NaN();
    assert(!decode());
    f = value;
  }
  float shadow[9] = {0, 0, 1, 480, 0, 1, 480, 512, 1};
  assert(DepthTileClear::Decode(shadow, 520, 520, 8192, 0x8777, false, c));
  assert(c.pitch == 13 && c.width == 12 && c.height == 64 && c.depth == 1);
  assert(!DepthTileClear::Decode(shadow, 520, 520, 8192, 0x8777, true, c));

  shadow[2] = shadow[5] = shadow[8] = -0x1.000002p-28f;
  assert(DepthTileClear::Decode(shadow, 520, 520, 8192, 0x8777, false, c) && c.depth == 0);
  assert(!DepthTileClear::Decode(shadow, 520, 520, 8192, 0x8777, true, c));
  shadow[2] = shadow[5] = shadow[8] = -0.5f;
  assert(!DepthTileClear::Decode(shadow, 520, 520, 8192, 0x8777, false, c));

  std::mt19937 rng(43);
  for (int i = 0; i < 30000; ++i) {
    const unsigned p = 1 + rng() % 32, x = rng() % p, y = rng() % 180;
    const unsigned w = 1 + rng() % (p - x), h = 1 + rng() % 80;
    const float l = x * 40, t = y * 8, r = (x + w) * 40, b = (y + h) * 8;
    const float v[9] = {l, t, 0, r, t, 0, r, b, 0};
    const bool valid = DepthTileClear::Decode(v, p * 40, p * 40, 8192, 0x8701, true, c);
    assert(valid == ((y + h - 1) * p + x + w <= 2048));
    if (valid) {
      assert(c.left == x && c.top == y && c.width == w && c.height == h && c.pitch == p);
    }
  }
  std::puts("Depth clear rectangle checks passed.");
}
