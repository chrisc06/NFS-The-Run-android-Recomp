#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/shadow_resolve.h"

#include <cassert>
#include <limits>

using namespace rex::gpu::vulkan::shadow;

int main() {
  static_assert(IsCascade(0x0C2A5000) && IsCascade(0x0C6A5000) && IsCascade(0x0CAA5000));
  static_assert(!IsCascade(0) && !IsCascade(kFirst - 1) && !IsCascade(kFirst + 4096));
  static_assert(!IsCascade(kEnd) && !IsCascade(kEnd + kBytes));
  static_assert(!Overlaps(kFirst - 32, 32) && Overlaps(kFirst - 32, 33));
  static_assert(!Overlaps(kFirst, 0) && !Overlaps(kEnd, 1));
  static_assert(Overlaps(kEnd - 1, 1) && Overlaps(kFirst - 1, UINT32_MAX));
  static_assert(!Overlaps(kFirst + kBytes, kBytes, kFirst, kFirst + kBytes));
  static_assert(!Overlaps(UINT32_MAX, UINT32_MAX));
  for (auto dest = kFirst; dest < kEnd; dest += kBytes) {
    assert(IsFullCopy(dest, dest, kBytes, 1024, 1024, 32, 0, 0));
    assert(!IsFullCopy(dest, dest + 32, kBytes, 1024, 1024, 32, 0, 0));
    assert(!IsFullCopy(dest, dest, kBytes - 1, 1024, 1024, 32, 0, 0));
    assert(!IsFullCopy(dest, dest, kBytes, 512, 1024, 32, 0, 0));
    assert(!IsFullCopy(dest, dest, kBytes, 1024, 512, 32, 0, 0));
    assert(!IsFullCopy(dest, dest, kBytes, 1024, 1024, 31, 0, 0));
    assert(!IsFullCopy(dest, dest, kBytes, 1024, 1024, 32, 1, 0));
    assert(!IsFullCopy(dest, dest, kBytes, 1024, 1024, 32, 0, 1));
  }
}
