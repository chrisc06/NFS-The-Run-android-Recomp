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

// A literal LOD of zero is equivalent only if level zero is the entire
// texture and minification cannot select a different filter. Check each
// instruction, since different samplers can reference the same fetch slot.
template <typename Bindings, typename ReadFetch>
bool CanUseSingleMip(const Bindings& bindings, ReadFetch read_fetch) {
  if (bindings.empty()) return false;
  for (const auto& binding : bindings) {
    const auto& instr = binding.fetch_instr;
    if (binding.fetch_constant >= 32 ||
        instr.opcode != decltype(instr.opcode)::kTextureFetch ||
        instr.dimension != decltype(instr.dimension)::k2D) {
      return false;
    }
    const auto fetch = read_fetch(binding.fetch_constant);
    // Matches the mip-page and level limits in GetSubresourcesFromFetchConstant.
    if (fetch.type != decltype(fetch.type)::kTexture ||
        fetch.dimension != decltype(fetch.dimension)::k2DOrStacked || fetch.stacked ||
        !(fetch.base_address & 0x1FFFFu) ||
        ((fetch.mip_address & 0x1FFFFu) && (fetch.mip_min_level || fetch.mip_max_level))) {
      return false;
    }
    const auto& attr = instr.attributes;
    using Filter = decltype(attr.min_filter);
    using Aniso = decltype(attr.aniso_filter);
    const auto min = attr.min_filter == Filter::kUseFetchConst ? fetch.min_filter : attr.min_filter;
    const auto mag = attr.mag_filter == Filter::kUseFetchConst ? fetch.mag_filter : attr.mag_filter;
    const auto aniso = attr.aniso_filter == Aniso::kUseFetchConst ? fetch.aniso_filter
                                                                  : attr.aniso_filter;
    if (min != mag || (min != Filter::kPoint && min != Filter::kLinear) ||
        (attr.use_computed_lod && aniso != Aniso::kDisabled)) {
      return false;
    }
  }
  return true;
}

// A nonzero payload together with the all-plain bit was previously unused.
// Low ten bits mark non-plain slots, all with the same swizzled sign byte.
// The other low slots are unsigned. Slots >= 10 always stay dynamic.
struct FixedSigns {
  static constexpr unsigned kSlots = 10;
  static constexpr unsigned kMask = (1u << kSlots) - 1;
  static constexpr unsigned kSigns[] = {0x55, 0xAA, 0x3F, 0xFF};

  static constexpr unsigned Decode(unsigned payload, unsigned slot) {
    return slot < kSlots && (payload & (1u << slot)) ? kSigns[(payload >> kSlots) & 3] : 0;
  }
};

template <typename Bindings, typename ReadFetch, typename ReadSigns>
unsigned ClassifyFixedSigns(const Bindings& bindings, ReadFetch read_fetch, ReadSigns read_signs) {
  unsigned checked = 0, mask = 0, common = 0;
  for (const auto& binding : bindings) {
    const unsigned slot = binding.fetch_constant;
    if (slot >= 32) return 0;
    if (slot >= FixedSigns::kSlots) continue;
    const unsigned bit = 1u << slot;
    if (checked & bit) continue;
    checked |= bit;
    const auto fetch = read_fetch(slot);
    if (fetch.type != decltype(fetch.type)::kTexture || fetch.num_format) return 0;
    if (!((fetch.dword_0 >> 2) & 0xFFu)) continue;
    const unsigned signs = read_signs(slot, fetch);
    if (!signs) continue;
    if (common && common != signs) return 0;
    common = signs;
    mask |= bit;
  }
  for (unsigned i = 0; i < 4; ++i) {
    if (common == FixedSigns::kSigns[i]) return mask | (i << FixedSigns::kSlots);
  }
  return 0;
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
