#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/dynamic_constants.h"

#include <array>
#include <cassert>
#include <cstdio>
#include <random>
#include <vector>

struct Info {
  std::uint64_t buffer, offset, range;
};
using Cache = rex::gpu::vulkan::DynamicConstantCache<Info, unsigned, 5>;

int main() {
  Cache cache;
  Info buffers[5] = {{1, 0, 64}, {1, 256, 64}, {1, 512, 16}, {1, 768, 160}, {1, 1024, 768}};
  auto& first = cache.Lookup(buffers);
  assert(!first.set);
  // An allocation failure must not make an unwritten set available.
  assert(!cache.Lookup(buffers).set);
  first.set = 123;
  buffers[1].offset = 4096;
  assert(cache.Lookup(buffers).set == 123);
  buffers[2].buffer = 2;
  assert(!cache.Lookup(buffers).set);
  cache.Lookup(buffers).set = 123;
  buffers[1].range += 64 * 16;
  assert(!cache.Lookup(buffers).set);
  buffers[2].offset = 1ull << 32;
  assert(Cache::Offset(buffers[2]) == 0);
  assert(cache.Lookup(buffers).bindings[2].offset == 1ull << 32);
  cache.Lookup(buffers).set = 456;
  buffers[2].offset += 256;
  assert(!cache.Lookup(buffers).set);
  cache.Lookup(buffers).set = 789;
  cache.Reset();
  assert(!cache.Lookup(buffers).set);

  // Simulate immutable descriptor sets, alternating shader ranges and buffer
  // pages. Draw offsets must reconstruct all five original slices exactly.
  std::mt19937 rng(50);
  unsigned hits = 0;
  std::vector<std::array<Info, 5>> sets;
  for (unsigned draw = 0; draw < 200000; ++draw) {
    if (draw % 2000 == 0) {
      cache.Reset();
      sets.clear();
    }
    for (auto& b : buffers) {
      b.offset = (rng() % 4096) * 256;
      if (rng() % 64 == 0) ++b.buffer;
    }
    buffers[1].range = (rng() % 8 + 1) * 16;
    buffers[2].range = (rng() % 4 + 1) * 16;
    auto& entry = cache.Lookup(buffers);
    if (!entry.set) {
      auto& set = sets.emplace_back();
      for (unsigned i = 0; i < 5; ++i) set[i] = entry.bindings[i];
      entry.set = static_cast<unsigned>(sets.size());
    } else {
      ++hits;
    }
    const auto& original = sets.at(entry.set - 1);
    for (unsigned i = 0; i < 5; ++i) {
      assert(buffers[i].buffer == original[i].buffer);
      assert(buffers[i].range == original[i].range);
      assert(buffers[i].offset == original[i].offset + Cache::Offset(buffers[i]));
    }
  }
  assert(hits > 0);
  std::printf("200000 uniform bindings matched, %u cache hits\n", hits);
}
