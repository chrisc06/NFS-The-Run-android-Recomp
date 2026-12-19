#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/scene_color_resolve.h"

#include <cassert>
#include <initializer_list>

using namespace rex::gpu::vulkan::scene_color;

int main() {
  static_assert(kBytes == 0x240000);
  static_assert(Matches(kIntermediate, 2) && Matches(kPresentation, 0));
  static_assert(!Matches(kIntermediate, 0) && !Matches(kPresentation, 2));
  static_assert(!Matches(0x1F6F8000, 0));
  static_assert(kHalfExtent == 0x230000 && kHalfOffset == 0x10000);
  static_assert(!IsHalfBase(0x0CDA5000) && !IsHalfBase(0x0D8E5000));
  static_assert(!IsHalfBase(kIntermediate) && !IsHalfBase(kPresentation));
  static_assert(!PairedBase(0x0CFE5000) && !PairedBase(0x0CFF5000));
  static_assert(!PairedBase(0x0D225000) && !PairedBase(0x0D235000));
  static_assert(!PairedBase(0x0D8E5000) && !PairedBase(kPresentation));
  for (auto base : {0x0D465000u, 0x0D6A5000u}) {
    assert(PairedBase(base) == base);
    assert(!OverlapsPair(0, 0, 0xFFFFFFFFu));
    assert(!OverlapsPair(base, 0, base - 1));
    assert(!OverlapsPair(base, base + kBytes, 0xFFFFFFFFu));
    assert(OverlapsPair(base, base - 4096, base));
    assert(OverlapsPair(base, base + kBytes - 1, base + kBytes));
    assert(OverlapsPair(base, base + kHalfOffset, base + kHalfOffset + 4095));
    assert(PairedBase(base + kHalfOffset) == base);
    assert(!PairedBase(base + 4096) && !PairedBase(base + kHalfOffset - 4096));
  }
  for (auto base : {0x0CFE5000u, 0x0CFF5000u, 0x0D225000u, 0x0D235000u,
                    0x0D465000u, 0x0D475000u, 0x0D6A5000u, 0x0D6B5000u}) {
    assert(!IsHalfBase(base + 4096) && !IsHalfBase(base - 4096));
    assert(IsHalfCopy(base, base, kHalfExtent, 512, 560, 32, 0, 0, 2));
    assert(!IsHalfCopy(base, base, kHalfExtent, 512, 560, 32, 0, 0, 0));
    assert(!IsHalfCopy(base, base, kHalfExtent, 512, 560, 32, 1, 0, 2));
    assert(!IsHalfCopy(base, base, kHalfExtent, 512, 560, 32, 0, 1, 2));
    assert(!IsHalfCopy(base, base, kHalfExtent, 512, 560, 16, 0, 0, 2));
    assert(!IsHalfCopy(base, base, kHalfExtent, 512, 576, 32, 0, 0, 2));
    assert(!IsHalfCopy(base, base, kHalfExtent, 1024, 560, 32, 0, 0, 2));
    assert(!IsHalfCopy(base, base, kHalfExtent - 4, 512, 560, 32, 0, 0, 2));
    assert(!IsHalfCopy(base, base + 4096, kHalfExtent, 512, 560, 32, 0, 0, 2));
    assert(!IsHalfCopy(base, base, kBytes * 2, 1024, 576, 32, 0, 0, 2));
  }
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
