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
  for (int t = 4000; t < 32000; t += 1000) assert(c.Update(0, t) == 2);
  assert(c.Update(0, 32999) == 2);
  assert(c.Update(2, 33000) == 2);
  assert(c.Update(0, 34000) == 2);
  for (int t = 35000; t < 64000; t += 1000) assert(c.Update(0, t) == 2);
  assert(c.Update(0, 64000) == 1);
  assert(c.Update(0, 65000) == 1);
  for (int t = 66000; t < 95000; t += 1000) assert(c.Update(0, t) == 1);
  assert(c.Update(0, 95000) == 0);
  assert(c.Update(4, 96000) == 3);
  assert(c.Update(-1, 97000) == 3);

  // A pause is not evidence that the phone kept cooling or stayed hot.
  Controller interrupted;
  assert(interrupted.Update(2, 0) == 2);
  assert(interrupted.Update(0, 1000) == 2);
  assert(interrupted.Update(0, 61000) == 2);
  for (int t = 62000; t < 91000; t += 1000) assert(interrupted.Update(0, t) == 2);
  assert(interrupted.Update(0, 91000) == 1);
  assert(interrupted.Update(2, 92000) == 2);
  assert(interrupted.Update(2, 152000) == 2);
  assert(interrupted.Update(3, 212000) == 3);
  assert(interrupted.Update(0, 213000) == 3);
  for (int t = 214000; t < 243000; t += 1000) assert(interrupted.Update(0, t) == 3);
  assert(interrupted.Update(-1, 243000) == 3);
  assert(interrupted.Update(0, 244000) == 3);
  assert(interrupted.Update(0, 50) == 3);

  BoundRate bound;
  assert(bound.Change(Geometry(3, Dynamic | Eighth)));
  assert(!bound.Change(Geometry(3, Dynamic | Half | Eighth)));
  assert(bound.Change(Geometry(3, Dynamic)));
  assert(!bound.Change(Geometry(2, Dynamic)));
  bound = {};
  assert(bound.Change(Geometry(2, Dynamic)));

  FrameRate frame;
  requested.store(0);
  assert(frame.Latch(123) == 0);
  requested.store(2);
  assert(frame.Latch(123) == 0);
  assert(frame.Latch(124) == 2);
  Controller hot;
  assert(hot.Update(2, 0) == 2);
  for (int t = 1000; t < 8000; t += 1000) assert(hot.Update(2, t) == 2);
  assert(hot.Update(2, 7999) == 2);
  assert(hot.Update(1, 8000) == 2);
  for (int t = 9000; t < 17000; t += 1000) assert(hot.Update(2, t) == 2);
  assert(hot.Update(2, 17000) == 3);
  for (int t = 18000; t < 48000; t += 1000) assert(hot.Update(0, t) == 3);
  assert(hot.Update(0, 48000) == 2);

  for (unsigned caps : {unsigned(Dynamic), Dynamic | Half, Dynamic | Eighth, Dynamic | Half | Eighth}) {
    assert(Geometry(0, caps).width == 1 && Geometry(0, caps).height == 1);
    assert(Geometry(1, caps).width == 2 && Geometry(1, caps).height == (caps & Half ? 1 : 2));
    assert(Geometry(2, caps).width == 2 && Geometry(2, caps).height == 2);
    assert(Geometry(3, caps).width == 2 && Geometry(3, caps).height == (caps & Eighth ? 4 : 2));
  }
  for (unsigned level = 0; level < 4; ++level)
    assert(Geometry(level, 0).width == 1 && Geometry(level, 0).height == 1);
}
