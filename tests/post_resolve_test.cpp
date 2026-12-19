#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/post_resolve.h"

#include <cassert>

using namespace rex::gpu::vulkan::post_resolve;

int main() {
  constexpr unsigned hdr = 0x0CFE5000;
  static_assert(IsHdrCopy(hdr, hdr, 0x480000, 1024, 560, 32, 0, 0));
  static_assert(!IsHdrCopy(hdr, hdr, 0x230000, 512, 560, 32, 0, 0));
  static_assert(!IsHdrCopy(hdr, hdr, 1024 * 560 * 8, 1024, 560, 32, 0, 0));
  static_assert(!IsHdrCopy(hdr, hdr + 4096, 0x480000, 1024, 560, 32, 0, 0));
  static_assert(!IsHdrCopy(hdr, hdr, 0x480000, 1024, 560, 31, 0, 0));
  static_assert(!IsHdrCopy(hdr, hdr, 0x480000, 1024, 560, 32, 0, 1));
  static_assert(!IsHdrCopy(hdr, hdr, 0x480000, 1024, 576, 32, 0, 0));
  struct Level {
    bool fixed;
    unsigned width, height, pitch, bytes;
  };
  constexpr Level levels[] = {
      {true, 512, 280, 16, 1179648}, {true, 256, 144, 8, 327680},
      {true, 128, 72, 4, 98304},     {true, 64, 40, 2, 32768},
      {true, 32, 24, 1, 8192},       {true, 16, 8, 1, 8192},
      {false, 256, 128, 8, 262144},  {false, 128, 64, 4, 65536},
      {false, 64, 32, 2, 16384},     {false, 32, 16, 1, 8192},
      {false, 16, 8, 1, 8192},       {false, 8, 8, 1, 8192},
  };
  constexpr unsigned b = 0x0D7E5000;
  for (auto [fixed, w, h, p, n] : levels) {
    assert(IsCopy(fixed, b, b, n, w, h, p, 0, 0));
    assert(!IsCopy(fixed, b, b, n, w, h + 1, p, 0, 0));
    assert(!IsCopy(fixed, b, b, n, w, h, p + 1, 0, 0));
    assert(!IsCopy(fixed, b, b, n, w, h, p, 1, 0));
    assert(!IsCopy(fixed, b, b, n, w, h, p, 0, 1));
    assert(!IsCopy(fixed, b, b, n - 8, w, h, p, 0, 0));
    assert(!IsCopy(fixed, b, b + 4096, n, w, h, p, 0, 0));
    assert(!IsCopy(fixed, b + 8, b + 8, n, w, h, p, 0, 0));
    if (w != 16) assert(!IsCopy(!fixed, b, b, n, w, h, p, 0, 0));
  }
  for (unsigned x = 0; x < 640; x += 8) {
    assert(SourceX(x / 40, (x % 80) / 8) == x);
  }
  static_assert(!IsLevel(false, 1024, 560));
  static_assert(!IsLevel(true, 512, 288));
}
