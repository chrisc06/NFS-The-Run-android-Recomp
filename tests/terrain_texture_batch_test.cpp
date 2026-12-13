// Standalone C++17 checks for terrain texture uploads within a geometry pass.
#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/terrain_texture_batch.h"

#include <cassert>
#include <cstdio>
#include <random>
#include <vector>

using rex::gpu::vulkan::GeometryPages;
using rex::gpu::vulkan::TerrainTextureBatch;

int main() {
  constexpr std::uint64_t shader = 0xA98965E44026C363ull;
  static_assert(TerrainTextureBatch::Matches(shader, 0x400037));
  static_assert(!TerrainTextureBatch::Matches(shader + 1, 0x400037));
  static_assert(!TerrainTextureBatch::Matches(shader, 0x400077));

  GeometryPages pages;
  pages.Begin();
  pages.Mark(4096, 8);
  TerrainTextureBatch batch;
  assert(!batch.Active());
  batch.Begin();
  batch.CheckRange(pages, 8192, 4096);
  batch.CheckImage(true, false, 8, 9);
  batch.CheckImage(true, true, 9, 9);
  assert(batch.Finish() && !batch.Active());

  // A 16 KiB host upload may touch a different 4 KiB page than the actual texture.
  batch.Begin();
  batch.CheckRange(pages, 0, 16384);
  batch.CheckRange(pages, 8192, 4096);
  batch.CheckImage(true, true, 9, 9);
  assert(!batch.Finish());
  batch.Begin();
  batch.CheckImage(true, false, 9, 9);
  batch.CheckImage(true, true, 9, 9);
  assert(!batch.Finish());
  batch.Begin();
  batch.CheckImage(false, true, 0, 9);
  assert(!batch.Finish());
  pages.Stop();
  batch.Begin();
  batch.CheckRange(pages, 8192, 4096);
  assert(!batch.Finish());

  // Use different lengths for the prefix, pass and upload stream. Grow the
  // vector between moves so an offset cannot accidentally rely on a stable pointer.
  std::mt19937 gen(37);
  for (unsigned test = 0; test < 2048; ++test) {
    std::vector<std::uintmax_t> prefix(gen() % 500 + 1, 19), pass{111, 222};
    auto stream = prefix;
    auto begin = stream.size();
    stream.insert(stream.end(), pass.begin(), pass.end());
    for (unsigned step = 0; step < 8; ++step) {
      for (unsigned n = gen() % 500; n; --n) {
        stream.push_back(gen());
        pass.push_back(stream.back());
      }
      const auto start = stream.size();
      for (unsigned n = 1 + gen() % 95; n; --n) stream.push_back(gen());
      if (step == 7) {
        // Conflict. Insert only the end command before this last upload.
        prefix.insert(prefix.end(), pass.begin(), pass.end());
        prefix.push_back(999);
        prefix.insert(prefix.end(), stream.begin() + start, stream.end());
        stream.push_back(999);
        TerrainTextureBatch::MoveTail(stream.data(), start, stream.size() - 1, stream.size());
        assert(stream == prefix);
      } else {
        prefix.insert(prefix.end(), stream.begin() + start, stream.end());
        begin += TerrainTextureBatch::MoveTail(stream.data(), begin, start, stream.size());
        assert(begin == prefix.size());
        assert(std::equal(prefix.begin(), prefix.end(), stream.begin()));
        assert(std::equal(pass.begin(), pass.end(), stream.begin() + begin, stream.end()));
      }
    }
  }
  std::puts("Terrain batch checks passed for 14336 moves and 2048 conflicts");
}
