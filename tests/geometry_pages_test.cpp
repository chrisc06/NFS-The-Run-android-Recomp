// Standalone C++17 checks for the geometry upload ordering guard.
#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/geometry_pages.h"

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <random>
#include <vector>

using rex::gpu::vulkan::GeometryPages;

int main() {
  GeometryPages pages;
  constexpr uint32_t size = GeometryPages::kBytes;
  assert(!pages.Available(0, 4));
  pages.Begin();
  assert(pages.Available(0, size));
  assert(!pages.Available(0, 0));
  assert(!pages.Available(size, 1));
  assert(!pages.Available(size - 1, 2));
  assert(!pages.Available(4, UINT32_MAX));
  pages.Mark(64 * 4096 - 1, 2);
  assert(!pages.Available(63 * 4096, 1));
  assert(!pages.Available(64 * 4096 + 4095, 1));
  assert(pages.Available(65 * 4096, 4096));
  assert(pages.Available(62 * 4096, 4096));
  pages.Mark(size - 1, 1);
  assert(!pages.Available(size - 4096, 4096));
  pages.Stop();
  assert(!pages.Available(0, 4096));
  pages.Begin();
  pages.Mark(UINT32_MAX, 4);
  assert(!pages.Enabled());
  pages.Begin();
  assert(pages.Available(0, size));
  pages.Mark(0, size);
  assert(!pages.Available(0, size));

  std::mt19937 rng(981376);
  std::vector<uint8_t> used(size >> 12);
  for (uint32_t pass = 0; pass < 1000; ++pass) {
    std::fill(used.begin(), used.end(), 0);
    pages.Begin();
    for (uint32_t op = 0; op < 512; ++op) {
      const uint32_t start = rng() % size;
      const uint32_t length = std::min<uint32_t>(size - start, 1 + rng() % (1 << 20));
      const auto first = used.begin() + (start >> 12);
      const auto end = used.begin() + ((start + length - 1) >> 12) + 1;
      const bool clear = std::find(first, end, 1) == end;
      assert(pages.Available(start, length) == clear);
      if (op % 2) {
        pages.Mark(start, length);
        std::fill(first, end, 1);
        assert(!pages.Available(start, length));
      }
    }
  }
  std::puts("Geometry page checks passed across 1000 passes and 512000 queries");
}
