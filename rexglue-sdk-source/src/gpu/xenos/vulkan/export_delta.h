#pragma once

#include <cstdint>
#include <cstring>

namespace rex::gpu::vulkan {

// Staging holds the post-draw stream followed by its pre-draw snapshot.
// The guest may use untouched words for unrelated CPU commands. Even a
// changed cache line must be merged one GPU-written dword at a time.
inline uint32_t MergeExportDelta(uint8_t* dst, const uint8_t* after, uint32_t bytes) {
  const uint8_t* before = after + bytes;
  uint32_t changed = 0;
  for (uint32_t block = 0; block < bytes;) {
    const uint32_t length = bytes - block < 64 ? bytes - block : 64;
    if (std::memcmp(before + block, after + block, length)) {
      for (uint32_t offset = block; offset + 4 <= block + length; offset += 4) {
        if (std::memcmp(before + offset, after + offset, 4)) {
          std::memcpy(dst + offset, after + offset, 4);
          ++changed;
        }
      }
    }
    block += length;
  }
  return changed;
}

}  // namespace rex::gpu::vulkan
