// Link against the APK's librexbase.so and rexglue_host_alloc_stub.cpp with NDK Clang C++23.
#include <rex/terrain_readback.h>

#include <array>
#include <atomic>
#include <barrier>
#include <chrono>
#include <cstdio>
#include <thread>

namespace {
constexpr unsigned kMaps = 4;
constexpr unsigned kBytes = 64 * 64 * 4;
constexpr unsigned kRounds = 128;
using Mask = std::array<std::uint8_t, kBytes>;

// The first and last addresses alias the same lock but have distinct storage.
constexpr std::array<unsigned, kMaps> physical = {
    0x0E2EE000, 0x0E2F2000, 0x0E2F6000, 0x0B3EE000};
constexpr unsigned Guest(unsigned base, unsigned view) {
  if (view == 0) return 0xA0000000 + base;
  if (view == 1) return 0xC0000000 + base;
  return 0xE0000000 + base - 4096;
}

constexpr std::uint8_t Pattern(unsigned round, unsigned slot, unsigned offset) {
  return std::uint8_t(round * 37 + slot * 73 + offset * 11 + (offset >> 8));
}
}  // namespace

int main() {
  std::array<Mask, kMaps> maps{};
  std::array<std::thread, kMaps> readers;
  std::barrier phase(kMaps + 1);
  std::atomic_uint mismatches{0};
  for (unsigned slot = 0; slot < kMaps; ++slot) {
    readers[slot] = std::thread([&, slot] {
      for (unsigned round = 1; round <= kRounds; ++round) {
        const auto guest = Guest(physical[slot], (round + slot) % 3);
        phase.arrive_and_wait();
        for (unsigned i = 0; i < kBytes; ++i) {
          const unsigned offset = (i + round * 137) % kBytes;
          const auto byte = rex::ReadTerrainByte(guest, &maps[slot][offset]);
          if (byte != Pattern(round, slot, offset)) ++mismatches;
        }
        phase.arrive_and_wait();
      }
    });
  }
  for (unsigned round = 1; round <= kRounds; ++round) {
    for (auto base : physical) {
      rex::BeginTerrainReadback(base);
      rex::BeginTerrainReadback(base);
    }
    for (unsigned slot = 0; slot < kMaps; ++slot) {
      maps[slot].fill(0);
      rex::FinishTerrainReadback(physical[slot]);
    }
    phase.arrive_and_wait();
    // A reader must not consume the intermediate buffer after the first copy.
    std::this_thread::sleep_for(std::chrono::microseconds(250));
    for (unsigned j = 0; j < kMaps; ++j) {
      const auto slot = (j + round) % kMaps;
      for (unsigned i = 0; i < kBytes; ++i) maps[slot][i] = Pattern(round, slot, i);
      rex::FinishTerrainReadback(physical[slot]);
    }
    phase.arrive_and_wait();
  }
  for (auto& reader : readers) reader.join();
  std::printf("%u terrain reads, %u mismatches\n", kMaps * kRounds * kBytes, mismatches.load());
  return mismatches.load() != 0;
}
