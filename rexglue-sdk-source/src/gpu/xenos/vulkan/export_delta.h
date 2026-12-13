#pragma once

#include <cstdint>
#include <cstring>
#if defined(__aarch64__) && defined(__ANDROID__)
#include <arm_neon.h>
#endif

namespace rex::gpu::vulkan {

// Staging holds the post-draw stream followed by its pre-draw snapshot.
// The guest may use untouched words for unrelated CPU commands. Even a
// changed cache line must be merged one GPU-written dword at a time.
inline uint32_t MergeExportDelta(uint8_t* dst, const uint8_t* after, uint32_t bytes) {
  const uint8_t* before = after + bytes;
  uint32_t changed = 0;
  // Compare 16 words together. Avoid a second pass over staging memory
  // when the entire line changed or the GPU left it untouched.
#if defined(__aarch64__) && defined(__ANDROID__)
  while (bytes >= 64) {
    const auto a = vld1q_u8(after);
    const auto b = vld1q_u8(after + 16);
    const auto c = vld1q_u8(after + 32);
    const auto d = vld1q_u8(after + 48);
    auto equal = [](uint8x16_t x, const uint8_t* y) {
      return vmovn_u32(vceqq_u32(vreinterpretq_u32_u8(x), vreinterpretq_u32_u8(vld1q_u8(y))));
    };
    const auto lo = vcombine_u16(equal(a, before), equal(b, before + 16));
    const auto hi = vcombine_u16(equal(c, before + 32), equal(d, before + 48));
    const auto matches = vcombine_u8(vmovn_u16(lo), vmovn_u16(hi));
    if (vminvq_u8(matches) != 255) {
      if (vmaxvq_u8(matches) == 0) {
        vst1q_u8(dst, a);
        vst1q_u8(dst + 16, b);
        vst1q_u8(dst + 32, c);
        vst1q_u8(dst + 48, d);
        changed += 16;
      } else {
        // Keep bit 0 of each four-bit field. Its bit index is the byte
        // offset of a changed word, leaving CPU-owned neighbors intact.
        const auto mask = vshrn_n_u16(vreinterpretq_u16_u8(matches), 4);
        uint64_t bits = ~vget_lane_u64(vreinterpret_u64_u8(mask), 0) & 0x1111111111111111ull;
        while (bits) {
          const unsigned offset = __builtin_ctzll(bits);
          std::memcpy(dst + offset, after + offset, 4);
          ++changed;
          bits &= bits - 1;
        }
      }
    }
    bytes -= 64;
    dst += 64;
    before += 64;
    after += 64;
  }
#endif
  for (uint32_t block = 0; block < bytes;) {
    const uint32_t length = bytes - block < 64 ? bytes - block : 64;
    if (std::memcmp(before + block, after + block, length)) {
      for (uint32_t offset = block; offset + 4 <= block + length; offset += 4) {
        if (std::memcmp(before + offset, after + offset, 4)) {
          std::memcpy(dst + offset, after + offset, 4);
          ++changed;
        }
      }
    }
    block += length;
  }
  return changed;
}

}  // namespace rex::gpu::vulkan
