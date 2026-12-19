#pragma once

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace nfs::pacing {

// The engine requests a fixed step after the title screen. Both clocks must
// continue to consume elapsed time at higher render rates. Leave the guest
// setting and the simulation tick multiplier alone.
constexpr bool UseElapsedTime(unsigned mode, unsigned tick_rate, double multiplier,
                              unsigned fixed_step, bool enabled) {
  return enabled && (mode == 2 || mode == 3) && tick_rate == 30 &&
         multiplier == 30.0 && fixed_step <= 1;
}

inline bool Enabled() {
  static const bool enabled = [] {
    const char* value = std::getenv("NFS_FRAME_PACING_60");
    return value && value[0] == '1' && !value[1];
  }();
  return enabled;
}

// The engine's frame-delta path advances the world on renders that fall
// between timer ticks. Override just the update routines' local flag.
// Changing the shared setting would also select a different timer mode.
constexpr bool UseFrameDelta(bool elapsed_clock, const char* option) {
  return elapsed_clock && option && option[0] == '1' && option[1] == '\0';
}

inline bool FrameDeltaEnabled() {
  static const bool enabled = UseFrameDelta(Enabled(), std::getenv("NFS_FRAME_DT"));
  return enabled;
}

// Profiling only. Compare unscaled elapsed time and simulation ticks with wall time,
// independently of how many buffers Vulkan submits. Start over on timer resets.
inline void Sample(std::uint32_t timer, std::uint32_t tick, double elapsed,
                   double multiplier, unsigned mode, bool variable_step) {
  static const bool profile_clock = [] {
    const char* profile = std::getenv("NFS_PROFILE_CPU");
    return profile && *profile == '1';
  }();
  if (!profile_clock) return;
  using Clock = std::chrono::steady_clock;
  struct Window {
    std::uint32_t timer, start_tick;
    Clock::time_point start;
    unsigned frames;
    double seconds;
  };
  static thread_local Window windows[2]{};
  const auto now = Clock::now();
  auto& w = windows[windows[0].timer == timer || !windows[0].timer ? 0 : 1];
  const double wall = std::chrono::duration<double>(now - w.start).count();
  if (timer != w.timer || tick < w.start_tick || wall > 4.0 || elapsed < 0.0) {
    w = {timer, tick, now, 0, 0.0};
    return;
  }
  ++w.frames;
  w.seconds += elapsed;
  if (wall < 2.0) return;
  std::fprintf(stderr, "NFS CLOCK id=%08X mode=%u multiplier=%.2f frames=%u "
                       "wall_s=%.4f raw_s=%.4f ticks=%u tick=%u pacing60=%d\n",
               timer, mode, multiplier, w.frames, wall, w.seconds,
               tick - w.start_tick, tick, int(variable_step));
  w = {timer, tick, now, 0, 0.0};
}

}  // namespace nfs::pacing
