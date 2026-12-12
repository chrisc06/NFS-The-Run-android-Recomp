#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/terrain_mask.h"

#include <cassert>
#include <cstdio>

using rex::gpu::vulkan::IsTerrainMaskResolve;

int main() {
  // Four color targets captured during the Altamont Pass Rd load.
  for (unsigned i = 0; i < 4; ++i) {
    assert(IsTerrainMaskResolve(16384, 0x00400040, 0x01000302, 0x00100000 | i, 0x01000050));
  }

  // This unrelated 64 x 32 pass runs every frame and copies the same byte count.
  assert(!IsTerrainMaskResolve(16384, 0x00200040, 0x0000F001, 0x00100000, 0x01000050));
  assert(!IsTerrainMaskResolve(8192, 0x00400040, 0x01000302, 0x00100000, 0x01000050));
  assert(!IsTerrainMaskResolve(16384, 0x00200040, 0x01000302, 0x00100000, 0x01000050));
  assert(!IsTerrainMaskResolve(16384, 0x00400040, 0x00000302, 0x00100000, 0x01000050));
  assert(!IsTerrainMaskResolve(16384, 0x00400040, 0x01000302, 0x00100004, 0x01000050));
  assert(!IsTerrainMaskResolve(16384, 0x00400040, 0x01000302, 0x00100000, 0x010000A0));
  std::puts("Terrain mask resolve checks passed.");
}
