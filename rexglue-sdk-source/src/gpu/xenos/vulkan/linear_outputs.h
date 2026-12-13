#pragma once

#include <cstdint>

namespace rex::gpu::vulkan {

// Mirror the gamma flags in UpdateSystemConstantValues. Check every possible
// output, including conditional writes, even if the current blend mask is zero.
template <typename IsGamma>
constexpr bool CanSkipOutputGamma(std::uint32_t written, bool gamma_as_unorm16,
                                  IsGamma is_gamma) {
  if (!written || (written & ~0xFu)) return false;
  if (gamma_as_unorm16) return true;
  for (unsigned i = 0; i < 4; ++i) {
    if ((written & (1u << i)) && is_gamma(i)) return false;
  }
  return true;
}

}  // namespace rex::gpu::vulkan
