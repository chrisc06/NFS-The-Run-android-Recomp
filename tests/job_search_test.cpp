#include "../pc/src/job_search.h"

#include <array>
#include <cassert>
#include <cstdio>
#include <random>

using Table = std::array<std::uint8_t, 4096>;
using nfs::jobs::CanSearch;
using nfs::jobs::Search;

static void Set(Table& table, unsigned slot, unsigned flags, unsigned rank) {
  auto* p = &table[slot * 8];
  p[3] = 1;
  p[4] = flags;
  p[5] = rank >> 16;
  p[6] = rank >> 8;
  p[7] = rank;
}

static unsigned Reference(const Table& table, unsigned mask) {
  unsigned best = UINT32_MAX;
  unsigned result = UINT32_MAX;
  for (unsigned i = 0; i < 512; ++i) {
    if (i >= 256 && i % 16 > 1) continue;
    const auto* p = &table[i * 8];
    if (!(p[0] | p[1] | p[2] | p[3]) || !(p[4] & mask)) continue;
    const unsigned rank = (p[5] << 16) | (p[6] << 8) | p[7];
    if (rank < best || (rank == best && (i & 1) && !(result & 1))) {
      best = rank;
      result = i;
    }
  }
  return result;
}

int main() {
  static_assert(CanSearch(0xFFC4A200, 256, 16));
  static_assert(!CanSearch(0, 256, 16) && !CanSearch(0x2008, 256, 16));
  static_assert(!CanSearch(0x2000, 254, 16) && !CanSearch(0x2000, 256, 15));
  static_assert(CanSearch(0xDFFFF000, 256, 16) && !CanSearch(0xDFFFF010, 256, 16));
  static_assert(CanSearch(0xE0000000, 256, 16));
  static_assert(CanSearch(0xFFFFF000, 256, 16) && !CanSearch(0xFFFFF010, 256, 16));

  alignas(16) Table table{};
  assert(Search(table.data(), 255) == UINT32_MAX);
  // The maximum priority still identifies a job, even when the other
  // lane is empty. Sweep the sparse blocks and every ignored slot too.
  for (unsigned i = 0; i < 512; ++i) {
    table.fill(0);
    Set(table, i, 1, 0xFFFFFF);
    assert(Search(table.data(), 1) == Reference(table, 1));
  }
  table.fill(0);
  Set(table, 2, 1, 0xFFFFFF);
  Set(table, 4, 1, 0xFFFFFF);
  Set(table, 258, 1, 0);
  assert(Search(table.data(), 1) == 2);
  Set(table, 497, 1, 0xFFFFFF);
  assert(Search(table.data(), 1) == 497);
  Set(table, 256, 2, 0);
  assert(Search(table.data(), 3) == 256);
  table[256 * 8 + 3] = 0;
  assert(Search(table.data(), 2) == UINT32_MAX);

  std::mt19937 rng(358);
  for (unsigned i = 0; i < 20000; ++i) {
    table.fill(0);
    for (unsigned j = 0; j < i % 80; ++j) {
      const auto slot = rng() % 512;
      Set(table, slot, rng(), rng() & (i % 2 ? 7u : 0xFFFFFFu));
      table[slot * 8 + 3] = 0;
      if (rng() % 3) table[slot * 8 + rng() % 4] = 1;
    }
    const auto mask = rng() & 255;
    assert(Search(table.data(), mask) == Reference(table, mask));
  }
  std::puts("Job search boundaries and 20000 table comparisons passed");
}
