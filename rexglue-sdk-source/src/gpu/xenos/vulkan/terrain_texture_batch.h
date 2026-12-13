#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

#include "geometry_pages.h"

namespace rex::gpu::vulkan {

// A texture upload may be recorded after a draw but replayed before the pass.
// Validate the actual uploaded pages as well as the resident parts of the
// source. Moving only part of a request could reorder dependent dispatches.
class TerrainTextureBatch {
 public:
  static constexpr bool Matches(std::uint64_t vertex_shader, std::uint32_t textures) {
    return vertex_shader == 0xA98965E44026C363ull && textures == 0x00400037;
  }

  void Begin() {
    active_ = true;
    safe_ = true;
  }
  bool Active() const { return active_; }
  void CheckRange(const GeometryPages& pages, std::uint32_t address, std::uint32_t bytes) {
    if (active_ && safe_) safe_ = pages.Available(address, bytes);
  }
  void CheckImage(bool unscaled_2d, bool unused, std::uint64_t last_use,
                  std::uint64_t submission) {
    if (active_) safe_ &= unscaled_2d && (unused || last_use < submission);
  }
  bool Finish() {
    active_ = false;
    return safe_;
  }

  // The range includes whole command headers and their inline payloads.
  // The old first command moves right by the number of inserted words.
  static std::size_t MoveTail(std::uintmax_t* words, std::size_t before,
                              std::size_t tail, std::size_t end) {
    std::rotate(words + before, words + tail, words + end);
    return end - tail;
  }

 private:
  bool active_ = false;
  bool safe_ = false;
};

}  // namespace rex::gpu::vulkan
