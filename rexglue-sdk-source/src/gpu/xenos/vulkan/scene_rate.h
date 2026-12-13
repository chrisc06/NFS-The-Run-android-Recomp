#pragma once

#include <atomic>
#include <cstdint>

namespace rex::gpu::vulkan::scene_rate {

// Android thermal severity levels NONE, LIGHT and MODERATE or higher.
// On the Find X10 the first CPU limit cut followed MODERATE by 14-19 s.
// Allow 8 s to filter short spikes while leaving time to reduce GPU load.
// Cooling must persist for 30 seconds per step. A hotter sample wins immediately.
struct Controller {
  unsigned level = 2;
  std::int64_t cooling_since = -1;
  std::int64_t hot_since = -1;
  std::int64_t last_sample = -1;
  bool initialized = false;

  unsigned Update(int status, std::int64_t now_ms) {
    // The HUD samples about once per second. Allow scheduling jitter but
    // don't count a suspended activity or stalled UI as continuous readings.
    if (status < 0 || last_sample < 0 || now_ms < last_sample || now_ms - last_sample > 3000) {
      hot_since = cooling_since = -1;
    }
    if (status < 0) return level;
    last_sample = now_ms;
    unsigned target = status == 0 ? 0 : status == 1 ? 1 : 2;
    if (status >= 2) {
      if (hot_since < 0) hot_since = now_ms;
      if (status >= 3 || now_ms - hot_since >= 8000) target = 3;
    } else {
      hot_since = -1;
    }
    if (!initialized || target >= level) {
      initialized = true;
      level = target;
      cooling_since = -1;
    } else if (cooling_since < 0) {
      cooling_since = now_ms;
    } else if (now_ms - cooling_since >= 30000) {
      --level;
      cooling_since = -1;
    }
    return level;
  }
};

// RenderPassKey uses bit 0 for depth and bits 1..4 for colour. Without
// depth the guest comparison field defaults to Never, which can still make
// the Vulkan state say depthTestEnable. It does not identify a scene draw.
constexpr bool HasSceneAttachments(unsigned mask) {
  return (mask & 1u) && (mask & 0x1eu);
}

struct Extent {
  unsigned width, height;
};

enum Capability : unsigned { Dynamic = 1, Half = 2, Eighth = 4 };

constexpr Extent Geometry(unsigned level, unsigned capabilities) {
  if (level == 0) return {1, 1};
  if (!(capabilities & Dynamic)) return {1, 1};
  if (level == 1 && (capabilities & Half)) return {2, 1};
  if (level == 3 && (capabilities & Eighth)) return {2, 4};
  return {2, 2};
}

// Dynamic state survives another dynamic graphics bind in the same command
// buffer. A fixed graphics pipeline invalidates it, even for a short overlay.
struct BoundRate {
  Extent current{};

  bool Change(Extent next) {
    if (current.width == next.width && current.height == next.height) return false;
    current = next;
    return true;
  }
};

inline std::atomic<unsigned> requested{2};

// The command processor may submit several command buffers for one game frame.
struct FrameRate {
  std::uint64_t frame = UINT64_MAX;
  unsigned level = 2;
  unsigned Latch(std::uint64_t next) {
    if (frame != next) {
      frame = next;
      level = requested.load(std::memory_order_relaxed);
    }
    return level;
  }
};
}  // namespace rex::gpu::vulkan::scene_rate
