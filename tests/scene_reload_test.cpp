#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/scene_reload.h"

#include <cassert>

using namespace rex::gpu::vulkan::scene_reload;

int main() {
  constexpr unsigned scene = 0x0CFE5000;
  for (unsigned i = 0; i < 4; ++i) {
    const unsigned base = scene + i * 0x240000;
    assert(Matches(false, base, 2, 1024, 560));
    assert(!Matches(false, base + 0x10000, 2, 1024, 560));
    assert(!Matches(false, base + 4096, 2, 1024, 560));
    assert(!Matches(false, base, 1, 1024, 560));
    assert(!Matches(false, base, 2, 512, 280));
    assert(Matches(true, base, 1, 1024, 560) == (i == 0));
  }
  static_assert(!Matches(false, 0x0D8E5000, 2, 1024, 560));
  static_assert(!Matches(true, scene, 2, 1024, 560));
  static_assert(Matches(true, 0x0D8E5000, 1, 512, 280));
  static_assert(Matches(true, 0x0D8A5000, 1, 256, 128));
  static_assert(!Matches(true, 0x0D8A5000, 1, 256, 144));
  static_assert(MatchesFixed(0x0DA25000, 1, 512, 280));
  static_assert(MatchesFixed(0x0DB65000, 1, 512, 280));
  static_assert(!MatchesFixed(0x0DA25000, 2, 512, 280));
  static_assert(!MatchesFixed(0x0DA26000, 1, 512, 280));
  static_assert(!MatchesFixed(0x0D8E5000, 1, 512, 280));
  static_assert(!MatchesFixed(0x0DB65000, 1, 256, 280));
  static_assert(!MatchesFixed(0x0DB65000, 1, 512, 288));
  static_assert(!MatchesFixed(0x0DB65000, 1, 256, 140));
  static_assert(!Matches(true, 0x0DA25000, 1, 512, 280));
  static_assert(!HasTiledLayout(true, 512, 280, 4096, 4096 * 280));
  static_assert(!HasTiledLayout(true, 512, 280, 2048, 2048 * 288));
  constexpr unsigned depth = 0x0FEC0000;
  constexpr auto right = depth + 0x10000;
  static_assert(IsDepthHalf(depth, depth, 0x230000, 512, 560, 32, 0, 0, 2));
  static_assert(IsDepthHalf(right, right, 0x230000, 512, 560, 32, 0, 0, 2));
  static_assert(!IsDepthHalf(depth, right, 0x230000, 512, 560, 32, 0, 0, 2));
  static_assert(!IsDepthHalf(depth, depth, 0x240000, 512, 560, 32, 0, 0, 2));
  static_assert(!IsDepthHalf(depth, depth, 0x230000, 512, 560, 16, 0, 0, 2));
  static_assert(!IsDepthHalf(depth, depth, 0x230000, 512, 560, 32, 1, 0, 2));
  static_assert(!IsDepthHalf(depth, depth, 0x230000, 512, 560, 32, 0, 1, 2));
  static_assert(!IsDepthHalf(depth, depth, 0x230000, 512, 560, 32, 0, 0, 1));
  static_assert(!IsDepthHalf(depth, depth, 0x230000, 1024, 560, 32, 0, 0, 2));
  static_assert(!IsDepthHalf(depth, depth, 0x230000, 512, 576, 32, 0, 0, 2));
  static_assert(!IsDepthHalf(right + 4096, right + 4096, 0x230000, 512, 560, 32, 0, 0, 2));
  static_assert(MatchesDepth(depth, 2, 1024, 560));
  static_assert(!MatchesDepth(scene, 2, 1024, 560));
  static_assert(!MatchesDepth(depth + 0x10000, 2, 1024, 560));
  static_assert(!MatchesDepth(depth, 1, 1024, 560));
  static_assert(!MatchesDepth(depth, 2, 512, 560));
  static_assert(!MatchesDepth(depth, 2, 1024, 576));
  static_assert(!MatchesDepth(0x0DA25000, 2, 512, 280));
  static_assert(!Matches(false, depth, 2, 1024, 560));
  static_assert(!HasTiledLayout(false, 1024, 560, 4096, 0x230000));
  static_assert(HasTiledLayout(false, 1024, 560, 4096, 0x240000));
  static_assert(!HasTiledLayout(false, 1024, 560, 4096, 4096 * 560));
  static_assert(!HasTiledLayout(false, 1024, 560, 8192, 0x480000));
  static_assert(HasTiledLayout(true, 1024, 560, 8192, 0x480000));
  static_assert(!HasTiledLayout(true, 1024, 560, 8192, 8192 * 560));
  static_assert(HasTiledLayout(true, 512, 280, 4096, 0x120000));
  static_assert(HasTiledLayout(true, 256, 128, 2048, 0x40000));
}
