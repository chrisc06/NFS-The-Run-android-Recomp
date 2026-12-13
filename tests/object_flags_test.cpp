#include "../pc/src/object_flags.h"

#include <cassert>
#include <random>

namespace {
union Register {
  std::uint64_t u64;
  std::uint32_t u32;
};

struct Context {
  Register r26, r29, r30, r31;
};

// The caller has already checked entry zero. The first active entry, if any,
// must be the last read. A fully inactive range must leave its last entry for
// the guest's loop increment.
void Check(std::uint32_t length, std::uint32_t active, std::uint64_t flags,
           std::uint64_t index) {
  constexpr std::uint64_t objects = 0x1FFFFFFF0;
  Context ctx{{index + length}, {objects}, {flags}, {index}};
  std::uint32_t reads = 0;
  const auto found = nfs::visibility::AdvanceInactiveObjects(ctx, [&](std::uint32_t address) {
    ++reads;
    assert(reads < length && reads <= active);
    assert(address == static_cast<std::uint32_t>(flags + 8ull * reads + 4));
    return reads == active ? 0x8000u : (reads * 73u) & 0x7FFFu;
  });
  const auto steps = active < length ? active : length - 1;
  assert(found == (active < length));
  assert(reads == steps);
  assert(ctx.r26.u64 == index + length);
  assert(ctx.r31.u64 == index + steps);
  assert(ctx.r30.u64 == flags + 8ull * steps);
  assert(ctx.r29.u64 == objects + 80ull * steps);
}
}  // namespace

int main() {
  for (std::uint32_t length = 1; length <= 128; ++length) {
    for (std::uint32_t active = 1; active <= length; ++active) {
      Check(length, active, 0xFFFFFFF8, UINT32_MAX - length);
      Check(length, active, 0x1DFFFFFF8, 0x100000020);
    }
  }
  std::mt19937 random(137);
  for (unsigned trial = 0; trial < 4096; ++trial) {
    const std::uint32_t length = 1 + random() % 4096;
    Check(length, 1 + random() % length, random() & ~7u, 42);
  }
}
