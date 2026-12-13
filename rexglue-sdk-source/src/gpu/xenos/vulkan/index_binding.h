#pragma once

#include <cstdint>

namespace rex::gpu::vulkan {

// vkCmdDrawIndexed reads the first element at bindOffset + firstIndex * width.
// Bind once at offset zero for a run of compatible draws in one command buffer.
template <class Buffer>
class IndexBinding {
 public:
  struct Draw {
    bool bind;
    std::uint64_t offset;
    std::uint32_t first_index;
  };

  void Reset() { width_ = 0; }

  Draw Prepare(Buffer buffer, std::uint64_t offset, std::uint32_t width,
               std::uint32_t count) {
    // Preserve the original binding for unsupported types, misaligned starts
    // and ranges that could overflow 32-bit byte arithmetic on the driver.
    const unsigned shift = width == 2 ? 1 : 2;
    if ((width != 2 && width != 4) || offset > UINT32_MAX || (offset & (width - 1)) ||
        count > ((UINT32_MAX - offset) >> shift)) {
      Reset();
      return {true, offset, 0};
    }
    const bool bind = width_ != width || buffer_ != buffer;
    buffer_ = buffer;
    width_ = width;
    return {bind, 0, static_cast<std::uint32_t>(offset) >> shift};
  }

 private:
  Buffer buffer_{};
  std::uint32_t width_ = 0;
};

}  // namespace rex::gpu::vulkan
