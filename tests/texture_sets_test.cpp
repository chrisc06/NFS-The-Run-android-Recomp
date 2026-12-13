#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/texture_sets.h"

#include <array>
#include <cassert>
#include <cstdio>
#include <random>
#include <vector>

struct Info {
  std::uint64_t imageView, imageLayout, sampler;
};
using Cache = rex::gpu::vulkan::TextureSetCache<unsigned, Info, unsigned>;

int main() {
  Cache cache;
  Info images[3] = {{8, 1, 0}, {2, 1, 0}, {7, 1, 0}};
  Info samplers[2] = {{0, 0, 21}, {0, 0, 51}};
  auto lookup = [&]() -> Cache::Entry& { return cache.Lookup(11, 2, images, 3, samplers, 2); };
  assert(!lookup().set);
  assert(!lookup().set);
  lookup().set = 41;
  assert(lookup().set == 41);
  // Force collisions by changing fields the fingerprint doesn't cover.
  images[1].imageView++;
  assert(!lookup().set);
  lookup().set = 42;
  images[0].imageLayout++;
  assert(!lookup().set);
  lookup().set = 43;
  samplers[1].sampler++;
  assert(!lookup().set);
  lookup().set = 44;
  assert(!cache.Lookup(11, 3, images, 3, samplers, 2).set);
  lookup().set = 45;
  assert(!cache.Lookup(12, 2, images, 3, samplers, 2).set);
  lookup().set = 46;
  cache.Reset();
  assert(!lookup().set);
  cache.Lookup(1, 3, nullptr, 0, samplers, 2).set = 81;
  assert(cache.Lookup(1, 3, nullptr, 0, samplers, 2).set == 81);
  cache.Lookup(1, 4, images, 3, nullptr, 0).set = 82;
  assert(cache.Lookup(1, 4, images, 3, nullptr, 0).set == 82);

  struct Set {
    unsigned layout;
    std::vector<Info> images, samplers;
  };
  std::mt19937 rng(51);
  unsigned hits = 0;
  std::vector<Set> sets;
  cache.Reset();
  for (unsigned draw = 0; draw < 200000; ++draw) {
    unsigned submission = draw / 500;
    if (draw % 500 == 0) sets.clear();
    unsigned key = rng() % 256;
    unsigned layout = key % 11;
    std::array<Info, 12> data{};
    unsigned n = 1 + key % 8;
    unsigned m = 1 + key % 4;
    for (unsigned i = 0; i < n; ++i) data[i] = {key + i, 5, 0};
    for (unsigned i = n; i < n + m; ++i) data[i] = {0, 0, 256 - key + i};
    if (rng() % 16 == 0) data[n / 2].imageLayout = 3;
    auto& entry = cache.Lookup(submission, layout, data.data(), n, data.data() + n, m);
    if (!entry.set) {
      sets.push_back({layout, entry.images, entry.samplers});
      entry.set = static_cast<unsigned>(sets.size());
    } else {
      ++hits;
    }
    const auto& original = sets.at(entry.set - 1);
    assert(original.layout == layout && original.images.size() == n && original.samplers.size() == m);
    for (unsigned i = 0; i < n; ++i) {
      assert(original.images[i].imageView == data[i].imageView);
      assert(original.images[i].imageLayout == data[i].imageLayout);
    }
    for (unsigned i = 0; i < m; ++i) assert(original.samplers[i].sampler == data[n + i].sampler);
  }
  assert(hits > 0);
  std::printf("200000 texture sets matched, %u cache hits\n", hits);
}
