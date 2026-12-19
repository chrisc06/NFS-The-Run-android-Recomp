#include "../pc/src/frame_pacing.h"

#include <cassert>
#include <initializer_list>
#include <limits>

using nfs::pacing::UseElapsedTime;

int main() {
  // The primary clock switches this flag on after leaving the title.
  for (unsigned fixed : {0, 1}) {
    assert(UseElapsedTime(2, 30, 30.0, fixed, true));
    assert(UseElapsedTime(3, 30, 30.0, fixed, true));
    assert(!UseElapsedTime(2, 30, 30.0, fixed, false));
    assert(!UseElapsedTime(3, 30, 30.0, fixed, false));
  }
  for (unsigned mode : {0, 1, 4, 5}) {
    assert(!UseElapsedTime(mode, 30, 30.0, 1, true));
  }
  static_assert(!UseElapsedTime(2, 30, 30.0, 2, true));
  static_assert(!UseElapsedTime(2, 60, 30.0, 1, true));
  static_assert(!UseElapsedTime(2, 30, 60.0, 1, true));
  static_assert(!UseElapsedTime(2, 30, std::numeric_limits<double>::quiet_NaN(), 1, true));
}
