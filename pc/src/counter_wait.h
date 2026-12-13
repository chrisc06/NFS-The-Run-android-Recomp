#pragma once

#include <cstdlib>
#include <cstdint>
#if defined(__ANDROID__)
#include <unistd.h>
#endif

namespace nfs {

// Each invocation waits on a different guest counter. Keep the history local
// to the wait so a long stall never penalizes the next short one.
class CounterWait {
 public:
  unsigned DelayMicros(std::uint32_t count) {
    if (count != last_) {
      last_ = count;
      unchanged_ = 0;
    } else if (unchanged_ < 40) {
      ++unchanged_;
    }
    if (unchanged_ < 32) return 0;
    return unchanged_ < 40 ? 60 : 160;
  }

#if defined(__ANDROID__)
  void Poll(std::uint32_t count) {
    static const bool enabled = [] {
      const char* mode = std::getenv("NFS_PACE_COUNTER_WAIT");
      return mode && mode[0] == '1';
    }();
    if (enabled) {
      if (auto delay = DelayMicros(count)) usleep(delay);
    }
  }
#endif

 private:
  std::uint32_t last_ = 0;
  unsigned unchanged_ = 0;
};

}  // namespace nfs
