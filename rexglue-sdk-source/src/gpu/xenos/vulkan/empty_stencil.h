#pragma once

#include <cstdint>

namespace rex::gpu::vulkan {

// The half-resolution pass uses ALWAYS with KEEP for fail, pass and
// depth-fail. Depth testing and writes and back-face stencil are disabled.
// Leave the graphics pipeline intact for any observable export or query.
constexpr bool IsEmptyStencilDraw(std::uint32_t depth_control, std::uint32_t color_mask,
                                  bool four_samples, bool vertex_export, bool pixel_export,
                                  bool active_query) {
  return depth_control == 0x00700761 && !color_mask && four_samples && !vertex_export &&
         !pixel_export && !active_query;
}

}  // namespace rex::gpu::vulkan
