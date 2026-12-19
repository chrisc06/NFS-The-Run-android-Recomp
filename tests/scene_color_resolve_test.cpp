#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/scene_color_resolve.h"

#include <cassert>
#include <initializer_list>

using namespace rex::gpu::vulkan::scene_color;

int main() {
  static_assert(kBytes == 0x240000);
  static_assert(Matches(kIntermediate, 2) && Matches(kPresentation, 0));
  static_assert(!Matches(kIntermediate, 0) && !Matches(kPresentation, 2));
  static_assert(!Matches(0x1F6F8000, 0));
  for (auto base : {kIntermediate, kPresentation}) {
    unsigned e = base == kIntermediate ? 2 : 0;
    assert(IsFullCopy(base, base, kBytes, 1024, 576, 32, 0, 0, e, true));
    assert(!IsFullCopy(base, base, kBytes, 1024, 576, 32, 0, 0, e, false));
    assert(!IsFullCopy(base, base, kBytes, 1024, 576, 32, 0, 0, e ^ 2, true));
    assert(!IsFullCopy(base, base, kBytes, 1024, 576, 32, 0, 1, e, true));
    assert(!IsFullCopy(base, base, kBytes, 1024, 576, 32, 1, 0, e, true));
    assert(!IsFullCopy(base, base, kBytes, 1024, 576, 40, 0, 0, e, true));
    assert(!IsFullCopy(base, base, kBytes, 1024, 544, 32, 0, 0, e, true));
    assert(!IsFullCopy(base, base, kBytes, 512, 576, 32, 0, 0, e, true));
    assert(!IsFullCopy(base, base + 4096, kBytes, 1024, 576, 32, 0, 0, e, true));
    assert(!IsFullCopy(base, base, kBytes - 1, 1024, 576, 32, 0, 0, e, true));
  }
}
