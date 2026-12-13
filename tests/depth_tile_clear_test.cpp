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
  assert(decode() && !c.clear_depth && c.clear_stencil && c.pitch == 12 && c.width == 12 && c.height == 33);
  assert(decode(0x8777) && c.clear_depth && c.clear_stencil && c.depth == 0);
  assert(decode(0x76) && c.clear_depth && !c.clear_stencil);
  assert(!c.CanSplitColor(0, 468, false, 264));
  assert(!decode(0x77));  // Stencil test enabled.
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

  float road[9] = {0, 0, 0, 480, 0, 0, 480, 280, 0};
  assert(DepthTileClear::Decode(road, 520, 520, 8192, 0x8777, true, c));
  assert(c.CanSplitColor(0, 1593, false, 280));
  assert(c.CanSplitColor(455, 0, false, 280));
  assert(!c.CanSplitColor(454, 0, false, 280));
  assert(!c.CanSplitColor(0, 455, true, 280));
  assert(c.CanSplitColor(0, 910, true, 280));
  assert(!c.CanSplitColor(1594, 0, false, 280));
  assert(!c.CanSplitColor(0, 1594, false, 280));
  assert(!c.CanSplitColor(0, 1593, false, 281));
  assert(!c.CanSplitColor(0, 1593, false, 279));
  assert(DepthTileClear::Decode(road, 520, 520, 8192, 0x8701, true, c));
  assert(!c.CanSplitColor(0, 1593, false, 280));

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
  // Compare the span check with individual tile ownership for both formats.
  for (int i = 0; i < 10000; ++i) {
    const unsigned p = 1 + rng() % 32, rows = 1 + rng() % (p < 4 ? 512 : 2048 / p);
    const float r = p * 40, b = rows * 8;
    const float v[9] = {0, 0, 0, r, 0, 0, r, b, 0};
    assert(DepthTileClear::Decode(v, p * 40, p * 40, 8192, 0x8777, true, c));
    unsigned color = rng() % 2048, depth = rng() % 2048;
    bool wide = rng() % 2;
    bool used[2048]{};
    bool safe = true;
    for (unsigned j = 0; j < p * rows && safe; ++j) {
      if (depth + j >= 2048) safe = false;
      else used[depth + j] = true;
    }
    for (unsigned j = 0; j < p * rows * (wide ? 2 : 1) && safe; ++j) {
      if (color + j >= 2048 || used[color + j]) safe = false;
    }
    assert(c.CanSplitColor(color, depth, wide, unsigned(b)) == safe);
  }
  std::puts("Depth clear rectangle checks passed.");
}
