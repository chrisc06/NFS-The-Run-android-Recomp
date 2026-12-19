#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdlib>

namespace rex::gpu::vulkan::export_batch {

inline bool Enabled() {
#if defined(__ANDROID__)
  static const bool enabled = [] {
    const char* flag = std::getenv("NFS_BATCH_EXPORTS");
    return flag && flag[0] == '1' && !flag[1];
  }();
  return enabled;
#else
  return false;
#endif
}

inline bool TerrainEnabled() {
#if defined(__ANDROID__)
  static const bool enabled = [] {
    const char* flag = std::getenv("NFS_BATCH_TERRAIN");
    return flag && flag[0] == '1' && !flag[1];
  }();
  return Enabled() && enabled;
#else
  return false;
#endif
}

constexpr bool CanDefer(bool terrain_map, std::size_t pending, std::uint64_t next_slot,
                        std::uint64_t submission, bool batch_terrain = false) {
  return (!terrain_map || batch_terrain) && pending < 14 && next_slot < submission;
}

template <typename Pending>
bool HasTerrain(const Pending& pending) {
  for (const auto& job : pending) {
    if (job.terrain_map) return true;
  }
  return false;
}

// Only at teardown, when a failed submission will never be retried. Published
// jobs have already left this list and release their own gates on the worker.
template <typename Pending, typename Finish>
void CancelUnsubmitted(Pending& pending, Finish finish) {
  for (const auto& job : pending) {
    if (job.terrain_map) finish(job.address);
  }
  pending.clear();
}

// Only retry before any render pass or queue state has been finalized.
template <typename Submit>
bool FlushForWait(Submit submit) {
  bool can_retry = false;
  if (submit(can_retry)) return true;
  return can_retry && submit(can_retry);
}

// Called with the worker's queue locked, after a successful vkQueueSubmit.
template <typename Pending, typename Queue, typename Fence>
void Publish(Pending& pending, Queue& worker, Fence fence) {
  for (auto& job : pending) {
    job.fence = fence;
    worker.push_back(job);
  }
  pending.clear();
}

}  // namespace rex::gpu::vulkan::export_batch
