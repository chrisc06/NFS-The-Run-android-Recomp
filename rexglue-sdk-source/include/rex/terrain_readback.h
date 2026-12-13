#pragma once

#include <cstdint>
#include <rex/platform.h>

namespace rex {

// Transfers use physical addresses. Guest reads supply the virtual map base.
REX_API void BeginTerrainReadback(std::uint32_t base);
REX_API void FinishTerrainReadback(std::uint32_t base);
REX_API std::uint8_t ReadTerrainByte(std::uint32_t guest_base, const volatile std::uint8_t* source);

}  // namespace rex
