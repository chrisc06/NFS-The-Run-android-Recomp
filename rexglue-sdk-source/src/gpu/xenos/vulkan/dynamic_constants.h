#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace rex::gpu::vulkan {

// Dynamic uniform descriptors keep the same buffer and range while individual
// draws supply the byte offsets. Only reuse sets from the current frame.
template <typename Info, typename Set, std::size_t Count>
class DynamicConstantCache {
 public:
  struct Entry {
    Info bindings[Count];
    Set set{};
  };

  void Reset() {
    for (auto& entry : entries_) entry.set = {};
  }

  static std::uint32_t Offset(const Info& info) {
    // An unusually large offset stays in the descriptor, without truncation.
    return info.offset <= UINT32_MAX ? static_cast<std::uint32_t>(info.offset) : 0;
  }

  Entry& Lookup(const Info (&source)[Count]) {
    // The two float constant ranges vary with the shader. Buffer pages usually
    // change much less often. A hash collision only evicts a lookup entry.
    std::uint32_t hash = 0;
    for (const auto& info : source) {
      hash = hash * 31 + static_cast<std::uint32_t>(info.range >> 4);
    }
    auto& entry = entries_[hash % entries_.size()];
    if (entry.set) {
      bool match = true;
      for (std::size_t i = 0; i < Count; ++i) {
        const auto& base = entry.bindings[i];
        if (base.buffer != source[i].buffer || base.range != source[i].range ||
            base.offset != source[i].offset - Offset(source[i])) {
          match = false;
          break;
        }
      }
      if (match) return entry;
    }
    // A caller publishes the new set only after vkUpdateDescriptorSets.
    entry.set = {};
    for (std::size_t i = 0; i < Count; ++i) {
      entry.bindings[i] = source[i];
      entry.bindings[i].offset -= Offset(source[i]);
    }
    return entry;
  }

 private:
  std::array<Entry, 64> entries_{};
};

}  // namespace rex::gpu::vulkan
