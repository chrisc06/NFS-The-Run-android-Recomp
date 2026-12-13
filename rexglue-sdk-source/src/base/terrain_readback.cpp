#if defined(__ANDROID__)
#include <rex/terrain_readback.h>

#include "terrain_readback_gate.h"

namespace rex {
namespace {

// Shared by the Vulkan and guest modules. Address reuse is common during
// streaming. A collision can only make a reader wait for another map too.
detail::TerrainReadbackGate& GateFor(std::uint32_t base) {
  static detail::TerrainReadbackGate gates[256];
  return gates[(base >> 12) & 255];
}

}  // namespace

void BeginTerrainReadback(std::uint32_t base) {
  GateFor(base).Begin();
}

void FinishTerrainReadback(std::uint32_t base) {
  GateFor(base).Finish();
}

std::uint8_t ReadTerrainByte(std::uint32_t guest_base, const volatile std::uint8_t* source) {
  return GateFor(detail::TerrainPhysicalBase(guest_base)).Read(source);
}

}  // namespace rex
#endif
