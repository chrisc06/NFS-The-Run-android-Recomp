#include "../pc/src/frame_idle.h"

#include <cassert>
#include <limits>

using nfs::pacing::FrameIdleMicros;
using nfs::pacing::IsFrameIdleTarget;
using nfs::pacing::UseFrameIdle;

int main() {
  static_assert(UseFrameIdle(true, "1"));
  static_assert(!UseFrameIdle(false, "1"));
  static_assert(!UseFrameIdle(true, nullptr));
  static_assert(!UseFrameIdle(true, ""));
  static_assert(!UseFrameIdle(true, "0"));
  static_assert(!UseFrameIdle(true, "10"));
  static_assert(IsFrameIdleTarget(2, 1.0 / 60.0));
  static_assert(IsFrameIdleTarget(2, 1.0f / 60.0f));
  static_assert(!IsFrameIdleTarget(2, 1.0 / 30.0));
  static_assert(!IsFrameIdleTarget(2, 1.0 / 120.0));
  static_assert(!IsFrameIdleTarget(3, 1.0 / 60.0));
  static_assert(!IsFrameIdleTarget(4, 1.0 / 60.0));
  constexpr auto nan = std::numeric_limits<double>::quiet_NaN();
  static_assert(!IsFrameIdleTarget(2, nan));

  // Large absolute timestamps ensure that subtraction occurs before conversion.
  constexpr auto start = (std::uint64_t{1} << 60) + 71;
  static_assert(FrameIdleMicros(1, start, start) == 500);
  static_assert(FrameIdleMicros(0.5, start, start) == 348);
  static_assert(FrameIdleMicros(1, start, start + 24'875) == 350);
  static_assert(FrameIdleMicros(1, start, start + 39'875) == 50);
  static_assert(FrameIdleMicros(1, start, start + 39'876) == 0);
  static_assert(FrameIdleMicros(1, start, start + 49'875) == 0);
  static_assert(FrameIdleMicros(1, start, start + 60'000) == 0);
  static_assert(FrameIdleMicros(1, start, start - 1) == 0);
  static_assert(FrameIdleMicros(1, 0, 0) == 0);
  static_assert(FrameIdleMicros(0.20, start, start) == 0);
  static_assert(FrameIdleMicros(-1, start, start) == 0);
  static_assert(FrameIdleMicros(17, start, start) == 0);
  static_assert(FrameIdleMicros(nan, start, start) == 0);
  static_assert(FrameIdleMicros(std::numeric_limits<double>::infinity(), start, start) == 0);

  // A callback must never increase the budget or consume the wake-up margin.
  for (unsigned ms = 1; ms <= 16; ++ms) {
    unsigned previous = 500;
    for (unsigned spent = 0; spent <= ms * 49'875 + 100; spent += 73) {
      const auto us = FrameIdleMicros(ms, start, start + spent);
      assert(us <= previous);
      assert(!us || (us >= 50 && spent + (us + 150) * 50 <= ms * 49'875));
      previous = us;
    }
    assert(!previous);
  }
}
