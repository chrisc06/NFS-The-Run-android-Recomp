#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/terrain_atlas.h"

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <random>
#include <vector>

using rex::gpu::vulkan::MergeExportDelta;
using rex::gpu::vulkan::TerrainAtlas;

static void TestInputs() {
  uint32_t vs[20] = {}, ps[1024] = {};
  vs[0] = vs[5] = vs[15] = ps[1019] = 0x3f800000;
  vs[10] = 0x3e800000;
  vs[11] = 0x80000000;
  vs[16] = vs[17] = 0x40000000;
  ps[0] = 0x44800000;
  ps[1] = 0x46800000;
  ps[5] = 0x4b000000;
  ps[6] = 0x4b021a51;
  ps[7] = 0x4b020000;
  uint8_t vertices[80] = {}, lookup[3072] = {};
  uint8_t order[] = {0, 0, 0, 2, 0, 3};
  for (int i = 0; i < 4; ++i) {
    auto* v = vertices + i * 20;
    v[0] = i & 1 ? 0x3f : 0xbf;
    v[4] = i & 2 ? 0x3f : 0xbf;
    v[1] = v[5] = 0x80;
    if (i & 1) { v[12] = 0x3f; v[13] = 0x80; }
    if (!(i & 2)) { v[16] = 0x3f; v[17] = 0x80; }
  }
  auto valid = [&] { return TerrainAtlas::Matches(vs, ps, vertices, order, lookup); };
  assert(valid());
  assert(!TerrainAtlas::Matches(vs, ps, vertices, order, nullptr));
  std::fill(lookup + 1024, lookup + 2048, 255);
  lookup[3070] = 3;
  lookup[3071] = 255;
  assert(valid());
  for (unsigned i : {0, 1022, 2048, 3070}) {
    lookup[i] = 4;
    assert(!valid());
    lookup[i] = 0;
  }
  order[5] = 5;
  assert(!valid());
  order[5] = 3;
  vertices[72] ^= 1;
  assert(!valid());
  vertices[72] ^= 1;
  vs[16] ^= 1;
  assert(!valid());
  vs[16] ^= 1;
  ps[1] ^= 1;
  assert(!valid());
}

int main() {
  TestInputs();
  struct Region { uint64_t srcOffset, dstOffset, size; };
  constexpr uint32_t n = 1 << 20;
  std::vector<uint8_t> full(2 * n), packed(TerrainAtlas::kStaging);
  std::vector<uint8_t> guest(n), expected(n);
  std::mt19937 rng(32064);
  for (int round = 0; round < 32; ++round) {
    for (auto& x : guest) x = uint8_t(rng());
    expected = guest;
    for (uint32_t j = 0; j < n; ++j) full[j] = full[n + j] = uint8_t(rng());
    for (uint32_t y = 0; y < 64; ++y) {
      for (uint32_t x = 0; x < 64; ++x) {
        const auto tile = (y / 32) * 16 + (x / 32);
        const auto offset = (tile * 1024 + (y % 32) * 32 + x % 32) * 16;
        for (unsigned j = 0; j < 16; j += 4) {
          if (round == 1 || (round > 1 && rng() % 3)) full[offset + j] ^= 1;
        }
      }
    }
    const uint32_t base = rng() & 0x1ff00000;
    for (bool before : {true, false}) {
      Region regions[2]{};
      TerrainAtlas::Regions(regions, base, before);
      for (auto region : regions) {
        assert(region.srcOffset >= base && region.srcOffset + region.size <= base + n);
        assert(region.dstOffset + region.size <= packed.size());
        std::memcpy(packed.data() + region.dstOffset,
                    full.data() + (before ? n : 0) + (region.srcOffset - base), region.size);
      }
    }
    const auto changed = MergeExportDelta(expected.data(), full.data(), n);
    assert(TerrainAtlas::Merge(guest.data(), packed.data()) == changed);
    assert(guest == expected);
  }
  std::puts("Terrain input guards and 32 full-stream comparisons passed");
}
