#pragma once
#include <array>
#include <cstdint>

namespace rex::gpu::vulkan {

// Conservatively track 4 KiB regions on both 4 KiB and 16 KiB hosts.
// A transfer cannot move ahead of an earlier read or upload of the same page.
class GeometryPages {
 public:
  static constexpr uint32_t kBytes = 512u << 20;
  void Begin() {
    used_.fill(0);
    enabled_ = true;
  }
  void Stop() { enabled_ = false; }
  bool Enabled() const { return enabled_; }

  bool Available(uint32_t address, uint32_t length) const {
    if (!enabled_ || !length || address >= kBytes || length > kBytes - address) return false;
    return Visit(address, length, [this](uint32_t i, uint64_t mask) {
      return !(used_[i] & mask);
    });
  }

  void Mark(uint32_t address, uint32_t length) {
    if (!enabled_) return;
    if (!length || address >= kBytes || length > kBytes - address) {
      Stop();
      return;
    }
    Visit(address, length, [this](uint32_t i, uint64_t mask) {
      used_[i] |= mask;
      return true;
    });
  }

 private:
  template <typename F>
  static bool Visit(uint32_t address, uint32_t length, F visit) {
    const uint32_t first = address >> 12;
    const uint32_t last = (address + length - 1) >> 12;
    for (uint32_t i = first >> 6; i <= (last >> 6); ++i) {
      uint64_t mask = UINT64_MAX;
      if (i == (first >> 6)) mask <<= first & 63;
      if (i == (last >> 6)) mask &= UINT64_MAX >> (63 - (last & 63));
      if (!visit(i, mask)) return false;
    }
    return true;
  }
  bool enabled_ = false;
  std::array<uint64_t, kBytes / 4096 / 64> used_{};
};

}  // namespace rex::gpu::vulkan
