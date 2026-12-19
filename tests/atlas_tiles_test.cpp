#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/atlas_tiles.h"

#include <cassert>
#include <cstdint>
#include <initializer_list>

using namespace rex::gpu::vulkan::atlas_tiles;

namespace {
constexpr auto kSecond = kBase + kSize;
constexpr auto kEnd = kSecond + kSize;
static_assert(Contains(kBase, kSize) && Contains(kSecond, kSize));
static_assert(!Contains(kBase - 1, 1) && !Contains(kEnd, 1));
static_assert(!Contains(kSecond - 1, 2) && !Contains(kSecond, kSize + 1));
static_assert(!Contains(kBase, 0) && !Contains(kEnd - 16, 0xFFFFFFFFu));
static_assert(kColumns == 16 && kRows == 32 && kMaxTiles == 64);
static_assert(kGuestTile == 16384 && kHostTile == 65536 && kSize == 0x800000);
static_assert(Matches(0x0ADE0000, 2048, 4096, 8192, 0x800000));
static_assert(Matches(0x0B5E0000, 2048, 4096, 8192, 0x800000));
static_assert(!Matches(kBase + 4096, 2048, 4096, 8192, kSize));
static_assert(!Matches(kEnd, 2048, 4096, 8192, kSize));
static_assert(!Matches(kBase, 1024, 4096, 8192, kSize));
static_assert(!Matches(kBase, 2048, 2048, 8192, kSize));
static_assert(!Matches(kBase, 2048, 4096, 4096, kSize));
static_assert(!Matches(kBase, 2048, 4096, 8192, kSize - 1));

struct Span {
  unsigned x, y, length;
};

// No runs means the caller must perform a full upload, including when a
// texture needs a refresh but the tracker didn't observe any writes.
void Check(const Upload& upload, std::initializer_list<Span> expected) {
  assert(upload.serial != 0 && upload.runs.size() == expected.size());
  unsigned offset = 0;
  auto it = upload.runs.begin();
  for (const auto& span : expected) {
    assert(it->x == span.x && it->y == span.y && it->length == span.length);
    assert(it->GuestOffset() == (16 * span.y + span.x) * 16384);
    assert(it->offset == offset);
    offset += span.length * 65536;
    ++it;
  }
  assert(upload.bytes == offset);
}

void TileAddresses() {
  Tracker tracker;
  for (auto base : {kBase, kSecond}) {
    tracker.Invalidate(base, base + kSize - 1);
    auto upload = tracker.Begin(base, 0);
    Check(upload, {});
    for (unsigned tile = 0; tile < 512; ++tile) {
      const auto address = base + tile * 16384;
      for (auto byte : {address, address + 16383}) {
        tracker.Invalidate(byte, byte);
        const auto previous = upload.serial;
        upload = tracker.Begin(base, previous);
        assert(upload.serial != previous);
        Check(upload, {{tile % 16, tile / 16, 1}});
      }
    }
  }
}

void RunsAndBoundaries() {
  Tracker tracker;
  auto first = tracker.Begin(kBase, 0);
  auto second = tracker.Begin(kSecond, 0);
  tracker.Invalidate(0, kBase - 1);
  tracker.Invalidate(kEnd, UINT32_MAX);
  tracker.Invalidate(kSecond + 10, kBase);
  // Overlapping writes and two separated spans. A range crossing a row
  // boundary must produce two compact bands, even for adjacent tile indices.
  auto tile = [](unsigned i) { return kBase + i * kGuestTile; };
  tracker.Invalidate(tile(14), tile(18) - 1);
  tracker.Invalidate(tile(6), tile(7));
  tracker.Invalidate(tile(2), tile(5) - 1);
  tracker.Invalidate(tile(3), tile(4));
  assert(tracker.Begin(kBase + 1, first.serial).serial == 0);
  first = tracker.Begin(kBase, first.serial);
  Check(first, {{2, 0, 3}, {6, 0, 2}, {14, 0, 2}, {0, 1, 2}});

  // The shared CPU/GPU write callback provides inclusive first and last bytes.
  tracker.Invalidate(kBase - 1, kBase);
  tracker.Invalidate(kSecond - 1, kSecond);
  tracker.Invalidate(kEnd - 1, kEnd);
  second = tracker.Begin(kSecond, second.serial);
  first = tracker.Begin(kBase, first.serial);
  Check(first, {{0, 0, 1}, {15, 31, 1}});
  Check(second, {{0, 0, 1}, {15, 31, 1}});

  tracker.Invalidate(kBase, tile(64) - 1);
  first = tracker.Begin(kBase, first.serial);
  Check(first, {{0, 0, 16}, {0, 1, 16}, {0, 2, 16}, {0, 3, 16}});
  tracker.Invalidate(kBase, tile(64));
  first = tracker.Begin(kBase, first.serial);
  Check(first, {});
  tracker.Invalidate(0, UINT32_MAX);
  first = tracker.Begin(kBase, first.serial);
  Check(first, {});
  Check(tracker.Begin(kSecond, second.serial), {});
  tracker.Invalidate(tile(100), tile(100));
  Check(tracker.Begin(kBase, first.serial), {{4, 6, 1}});
}

void ImageLifetime() {
  Tracker tracker;
  auto original = tracker.Begin(kBase, 0);
  Check(original, {});
  tracker.Invalidate(kBase, kBase);
  auto pending = tracker.Begin(kBase, original.serial);
  Check(pending, {{0, 0, 1}});
  // This write occurs after Begin but before the image adopts pending.serial.
  tracker.Invalidate(kBase + kGuestTile, kBase + kGuestTile);
  auto failed = tracker.Begin(kBase, pending.serial);
  Check(failed, {{1, 0, 1}});
  // Failed recording keeps the previous image serial. Further writes alone
  // cannot reconstruct the dropped tile, so retry must replace the full image.
  tracker.Invalidate(kSecond - 1, kSecond - 1);
  original = tracker.Begin(kBase, pending.serial);
  Check(original, {});
  tracker.Invalidate(kBase, kBase);
  auto alias = tracker.Begin(kBase, 0);
  Check(alias, {});
  assert(alias.serial != original.serial);
  tracker.Invalidate(kBase, kBase);
  original = tracker.Begin(kBase, original.serial);
  Check(original, {});
  Check(tracker.Begin(kBase, original.serial), {});
}
}  // namespace

int main() {
  TileAddresses();
  RunsAndBoundaries();
  ImageLifetime();
}
