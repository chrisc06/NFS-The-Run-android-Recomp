#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/index_binding.h"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <random>

using Binding = rex::gpu::vulkan::IndexBinding<std::uint32_t>;

int main() {
  Binding state;
  auto first = state.Prepare(1, 200, 2, 10);
  assert(first.bind && first.offset == 0 && first.first_index == 100);
  auto next = state.Prepare(1, 80, 2, 20);
  assert(!next.bind && next.first_index == 40);
  assert(state.Prepare(1, 80, 4, 20).bind);
  assert(state.Prepare(2, 80, 4, 20).bind);
  state.Reset();
  assert(state.Prepare(2, 80, 4, 20).bind);
  for (std::uint64_t offset : {3ull, 0xfffffff8ull, 0x100000000ull, UINT64_MAX - 1ull}) {
    auto fallback = state.Prepare(2, offset, 4, 3);
    assert(fallback.bind && fallback.offset == offset && fallback.first_index == 0);
    assert(state.Prepare(2, 80, 4, 20).bind);
  }
  assert(state.Prepare(2, 80, 1, 20).offset == 80);
  assert(state.Prepare(2, 80, 4, UINT32_MAX).offset == 80);

  std::mt19937 rng(358);
  std::uint32_t bound_buffer = 0, bound_width = 0;
  std::uint64_t bound_offset = 0;
  state.Reset();
  unsigned saved = 0;
  for (unsigned i = 0; i < 250000; ++i) {
    if (i % 173 == 0) {
      state.Reset();
      bound_width = 0;
    }
    const std::uint32_t width = rng() % 3 ? 2 : 4;
    const std::uint32_t buffer = 1 + rng() % 3;
    const std::uint64_t offset = (rng() & 0x1fffffff) & ~(width - 1);
    const std::uint32_t count = 1 + rng() % 65536;
    const auto draw = state.Prepare(buffer, offset, width, count);
    if (draw.bind) {
      bound_buffer = buffer;
      bound_width = width;
      bound_offset = draw.offset;
    } else {
      ++saved;
    }
    assert(bound_buffer == buffer && bound_width == width);
    assert(bound_offset + std::uint64_t(draw.first_index) * width == offset);
    assert(bound_offset + std::uint64_t(draw.first_index + count) * width == offset + count * width);
  }
  assert(saved > 0);
  std::puts("Index binding boundaries and 250000 draw ranges passed");
}
