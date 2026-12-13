#pragma once

#include <chrono>
#include <cstdint>
#if defined(__ANDROID__)
#include <cstdlib>
#include <unistd.h>
#endif

namespace nfs {

// A waiter can take work from three queues. Back off only when a burst of
// complete searches for the same waiter found nothing on this host thread.
class JobWait {
 public:
  using Clock = std::chrono::steady_clock;

  template <typename Now>
  bool ShouldPause(std::uint32_t waiter, bool worked, Now now) {
    if (worked) {
      misses_ = 0;
      return false;
    }
    if (!misses_ || waiter != waiter_) {
      waiter_ = waiter;
      start_ = now();
      misses_ = 1;
      return false;
    }
    if (++misses_ < 32) return false;
    misses_ = 0;
    return now() - start_ <= std::chrono::microseconds(250);
  }

 private:
  Clock::time_point start_{};
  std::uint32_t waiter_ = 0;
  unsigned misses_ = 0;
};

#if defined(__ANDROID__)
inline void AfterJobSearch(std::uint32_t waiter, bool worked) {
  static const bool enabled = [] {
    const char* value = std::getenv("NFS_PACE_EMPTY_JOBS");
    return value && value[0] == '1';
  }();
  if (!enabled) return;
  static thread_local JobWait wait;
  if (wait.ShouldPause(waiter, worked, JobWait::Clock::now)) usleep(25);
}
#endif

}  // namespace nfs
