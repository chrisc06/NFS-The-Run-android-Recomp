// Compile as a standalone C++17 executable, no Vulkan driver or game data needed.
#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/export_delta.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <random>
#include <vector>

using rex::gpu::vulkan::MergeExportDelta;

static bool Check(uint32_t bytes, uint32_t step) {
  std::mt19937 rng(bytes + step);
  std::vector<uint8_t> staging(2 * bytes + 2, 0xAA), cpu(bytes + 2, 0xBB);
  // Deliberately use misaligned spans and separate CPU contents.
  auto* after = staging.data() + 1;
  auto* before = after + bytes;
  for (uint32_t i = 0; i < bytes; ++i) {
    before[i] = after[i] = static_cast<uint8_t>(rng());
    cpu[i + 1] = static_cast<uint8_t>(rng());
  }
  auto expected = cpu;
  uint32_t count = 0;
  if (step) {
    for (uint32_t i = 0; i < bytes; i += 4) {
      if ((i / 4) % step && i != bytes - 4 && i != 60 && i != 64) continue;
      after[i + (rng() % 4)] ^= 0x80;
      std::copy_n(after + i, 4, expected.data() + 1 + i);
      ++count;
    }
  }
  const auto changed = MergeExportDelta(cpu.data() + 1, after, bytes);
  return cpu == expected && changed == count;
}

// Exercise every pattern within one 64-byte line, including split writes
// around CPU-owned words. Run this test on Android ARM64 for the NEON path.
static bool CheckLineMasks() {
  uint8_t staging[128] = {};
  uint8_t cpu[64];
  for (uint32_t mask = 0; mask < 65536; ++mask) {
    std::fill_n(cpu, 64, 0xBB);
    unsigned expected = 0;
    for (unsigned word = 0; word < 16; ++word) {
      const bool changed = (mask >> word) & 1;
      staging[word * 4 + word % 4] = changed ? 0xA5 : 0;
      expected += changed;
    }
    if (MergeExportDelta(cpu, staging, 64) != expected) return false;
    for (unsigned i = 0; i < 64; ++i) {
      if (cpu[i] != (((mask >> (i / 4)) & 1) ? staging[i] : 0xBB)) return false;
    }
  }
  return true;
}

int main() {
  if (!CheckLineMasks()) {
    std::fputs("Export line mask mismatch\n", stderr);
    return 1;
  }
  for (uint32_t bytes : {0u, 4u, 60u, 64u, 68u, 128u, 1048576u}) {
    for (uint32_t step : {0u, 1u, 3u, 97u, 4096u}) {
      if (!Check(bytes, step)) {
        std::fprintf(stderr, "Mismatch at %u bytes, step %u\n", bytes, step);
        return 1;
      }
    }
  }
  std::puts("65536 line masks and 35 export snapshot merge tests passed");
}
