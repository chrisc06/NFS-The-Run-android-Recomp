#pragma once

#include <atomic>
#include <cstdint>

namespace rex::gpu::vulkan::hud {

// Count accepted game refreshes, never Android UI redraws or rejected swaps.
inline std::atomic<std::uint32_t> frames{0};

// Low 16 bits count concurrent workers. The generation in the upper half
// makes even a shader that finished between two UI polls visible.
inline std::atomic<std::uint32_t> shaders{0};

struct ShaderWork {
  ShaderWork() { shaders.fetch_add(1, std::memory_order_relaxed); }
  ~ShaderWork() { shaders.fetch_add(0xffffu, std::memory_order_relaxed); }
  ShaderWork(const ShaderWork&) = delete;
  ShaderWork& operator=(const ShaderWork&) = delete;
};

inline std::uint64_t Snapshot() {
  return (std::uint64_t{shaders.load(std::memory_order_relaxed)} << 32) |
         frames.load(std::memory_order_relaxed);
}

}  // namespace rex::gpu::vulkan::hud
