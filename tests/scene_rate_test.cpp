#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/scene_rate.h"

#include <cassert>
#include <initializer_list>

using namespace rex::gpu::vulkan::scene_rate;

int main() {
  // Check all combinations, including color-only overlays with Never depth.
  for (unsigned colors = 0; colors < 16; ++colors) {
    assert(!HasSceneAttachments(colors << 1));
    assert(HasSceneAttachments((colors << 1) | 1) == (colors != 0));
  }

  Controller c;
  assert(c.Update(0, 0) == 0);
  assert(c.Update(1, 1000) == 1);
  assert(c.Update(2, 2000) == 2);
  assert(c.Update(0, 3000) == 2);
  assert(c.Update(0, 32999) == 2);
  assert(c.Update(2, 33000) == 2);
  assert(c.Update(0, 34000) == 2);
  assert(c.Update(0, 64000) == 1);
  assert(c.Update(0, 65000) == 1);
  assert(c.Update(0, 95000) == 0);
  assert(c.Update(4, 96000) == 3);
  assert(c.Update(-1, 97000) == 3);

  FrameRate frame;
  requested.store(0);
  assert(frame.Latch(123) == 0);
  requested.store(2);
  assert(frame.Latch(123) == 0);
  assert(frame.Latch(124) == 2);
  Controller hot;
  assert(hot.Update(2, 0) == 2);
  assert(hot.Update(2, 19999) == 2);
  assert(hot.Update(1, 20000) == 2);
  assert(hot.Update(2, 21000) == 2);
  assert(hot.Update(2, 41000) == 3);
  assert(hot.Update(0, 42000) == 3);
  assert(hot.Update(0, 72000) == 2);

  for (unsigned caps : {unsigned(Dynamic), Dynamic | Half, Dynamic | Eighth, Dynamic | Half | Eighth}) {
    assert(Geometry(0, caps).width == 1 && Geometry(0, caps).height == 1);
    assert(Geometry(1, caps).width == 2 && Geometry(1, caps).height == (caps & Half ? 1 : 2));
    assert(Geometry(2, caps).width == 2 && Geometry(2, caps).height == 2);
    assert(Geometry(3, caps).width == 2 && Geometry(3, caps).height == (caps & Eighth ? 4 : 2));
  }
  for (unsigned level = 0; level < 4; ++level)
    assert(Geometry(level, 0).width == 1 && Geometry(level, 0).height == 1);
}
