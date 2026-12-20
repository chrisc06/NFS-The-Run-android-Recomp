#pragma once

#include <cstdint>

namespace rex::gpu::vulkan {

struct PlainSamples {
  bool all = false;
  std::uint32_t mask = 0;
};

// Check the current draw, not the previous RequestTextures bindings. All four
// input signs must be unsigned, so any swizzle (including 0/1) stays unsigned.
// Fractional sampling also guarantees that the integer scale is zero.
template <typename Bindings, typename ReadFetch>
PlainSamples ClassifyPlainSamples(const Bindings& bindings, ReadFetch read_fetch, bool mixed) {
  std::uint32_t checked = 0, plain = 0;
  for (const auto& binding : bindings) {
    const auto index = binding.fetch_constant;
    if (index >= 32) return {};
    const auto bit = std::uint32_t{1} << index;
    if (checked & bit) continue;
    const auto fetch = read_fetch(index);
    if (fetch.type != decltype(fetch.type)::kTexture) return {};
    if (!fetch.num_format && !((fetch.dword_0 >> 2) & 0xFFu)) {
      plain |= bit;
    } else if (!mixed) {
      return {};
    }
    checked |= bit;
  }
  // The all-plain key includes all 32 fetch slots. Mixed draws have 12 bits
  // available and always use the generic path for slots 12 through 31.
  if (checked && checked == plain) return {true, 0};
  return {false, plain & 0xFFFu};
}

template <typename Bindings, typename ReadFetch>
bool CanUsePlainSamples(const Bindings& bindings, ReadFetch read_fetch) {
  return ClassifyPlainSamples(bindings, read_fetch, false).all;
}

// Called only when selecting a draw on the command processor. Limit each
// shader to one extra pattern, and recheck all its slots on each reuse.
class PlainSlotPattern {
 public:
  std::uint32_t Select(std::uint32_t eligible) {
    if (!slots_) slots_ = eligible;
    return (eligible & slots_) == slots_ ? slots_ : 0;
  }

 private:
  std::uint32_t slots_ = 0;
};

}  // namespace rex::gpu::vulkan
