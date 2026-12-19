#pragma once

#include <cstdint>

#if defined(__ANDROID__)
#include "frame_pacing.h"
#include <unistd.h>
#endif

namespace nfs::pacing {

constexpr bool UseFrameIdle(bool pacing, const char* option) {
  return pacing && option && option[0] == '1' && !option[1];
}

constexpr bool IsFrameIdleTarget(unsigned mode, double target_s) {
  return mode == 2 && target_s >= 1.0 / 60.0 - 1e-9 && target_s <= 1.0 / 60.0 + 1e-9;
}

// sub_82CD1FE0 computed f31 in guest milliseconds before checking for work.
// Charge time spent in the callbacks against that estimate. sub_82E2E468
// assumes 49.875 MHz, while ReXGlue advances 50 ticks per host microsecond.
constexpr unsigned FrameIdleMicros(double remaining_ms, std::uint64_t sample_tick,
                                   std::uint64_t now_tick) {
  if (!sample_tick || now_tick < sample_tick ||
      !(remaining_ms > 0.20 && remaining_ms <= 1000.0 / 60.0 + 1e-6)) {
    return 0;
  }
  const double ticks_left = remaining_ms * 49'875.0 - double(now_tick - sample_tick);
  if (ticks_left < 200 * 50) return 0;
  // Leave the last 150 us to the guest and return frequently to check for work.
  const unsigned budget = static_cast<unsigned>(ticks_left / 50) - 150;
  return budget < 500 ? budget : 500;
}

#if defined(__ANDROID__)
inline bool FrameIdleEnabled(unsigned mode, double target_s) {
  static const bool enabled = UseFrameIdle(Enabled(), std::getenv("NFS_FRAME_IDLE"));
  return enabled && IsFrameIdleTarget(mode, target_s);
}

// Call only on the two idle branches. The guest re-reads the timebase on
// its next iteration, including early wakeups. Never change its accumulator.
inline void IdleFrameTail(double remaining_ms, std::uint64_t sample_tick,
                          std::uint64_t now_tick) {
  const unsigned us = FrameIdleMicros(remaining_ms, sample_tick, now_tick);
  if (!us) return;
  static const bool profile = [] {
    const char* flag = std::getenv("NFS_PROFILE_CPU");
    return flag && flag[0] == '1' && !flag[1];
  }();
  if (!profile) {
    usleep(us);
    return;
  }
  using namespace std::chrono;
  static thread_local unsigned waits = 0, requested = 0;
  static thread_local microseconds elapsed{};
  const auto start = steady_clock::now();
  usleep(us);
  elapsed += duration_cast<microseconds>(steady_clock::now() - start);
  requested += us;
  if (++waits == 256) {
    std::fprintf(stderr, "NFS IDLE waits=%u requested_us=%u elapsed_us=%lld\n",
                 waits, requested, static_cast<long long>(elapsed.count()));
    waits = requested = 0;
    elapsed = {};
  }
}
#endif

}  // namespace nfs::pacing
