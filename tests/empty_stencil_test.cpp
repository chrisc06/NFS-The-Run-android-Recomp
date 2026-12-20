#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/empty_stencil.h"

#include <cassert>

int main() {
  using rex::gpu::vulkan::IsEmptyStencilDraw;
  constexpr unsigned keep = 0x00700761;
  static_assert(IsEmptyStencilDraw(keep, 0, true, false, false, false));
  for (int bit = 0; bit < 32; ++bit) {
    assert(!IsEmptyStencilDraw(keep ^ (1u << bit), 0, true, false, false, false));
    assert(!IsEmptyStencilDraw(keep, 1u << bit, true, false, false, false));
  }
  for (int bits = 1; bits < 16; ++bits) {
    assert(!IsEmptyStencilDraw(keep, 0, !(bits & 1), bits & 2, bits & 4, bits & 8));
  }
}
