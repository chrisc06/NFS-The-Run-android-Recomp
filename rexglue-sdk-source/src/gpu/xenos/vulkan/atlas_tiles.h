#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace rex::gpu::vulkan::atlas_tiles {

inline bool Enabled() {
#if defined(__ANDROID__)
  const char* mode = std::getenv("NFS_ATLAS_TILES");
  return mode && mode[0] == '1' && !mode[1];
#else
  return false;
#endif
}

// Two adjacent DXT5 terrain atlases. A 32x32 block tile is contiguous in
// the guest and expands to 128x128 RGBA8 pixels in the staging buffer.
constexpr std::uint32_t kBase = 0x0ADE0000;
constexpr std::uint32_t kColumns = 16, kRows = 32;
constexpr std::uint32_t kGuestTile = 32 * 32 * 16;
constexpr std::uint32_t kHostTile = 128 * 128 * 4;
constexpr std::uint32_t kSize = kColumns * kRows * kGuestTile;
constexpr std::uint32_t kMaxTiles = 64;

constexpr bool Matches(std::uint32_t base, std::uint32_t width, std::uint32_t height,
                       std::uint32_t pitch, std::uint32_t bytes) {
  return (base == kBase || base == kBase + kSize) && width == 2048 && height == 4096 &&
         pitch == 512 * 16 && bytes == kSize;
}

constexpr bool Contains(std::uint32_t first, std::uint32_t length) {
  return first >= kBase && first < kBase + 2 * kSize && length &&
         length <= kSize - (first - kBase) % kSize;
}

struct Run {
  std::uint32_t x, y, length, offset;
  std::uint32_t GuestOffset() const { return (y * kColumns + x) * kGuestTile; }
};

struct Upload {
  std::uint64_t serial = 0;
  std::uint32_t bytes = 0;
  std::vector<Run> runs;
};

// Both methods run under the shared-memory watch lock. The cached image
// receives the new serial only after successful command recording. A failed
// upload or a new image (including an alias) must start with a full load.
class Tracker {
 public:
  void Invalidate(std::uint32_t first, std::uint32_t last) {
    if (last < kBase || first >= kBase + 2 * kSize || last < first) return;
    const auto lo = (std::max(kBase, first) - kBase) / kGuestTile;
    const auto hi = (std::min(kBase + 2 * kSize - 1, last) - kBase) / kGuestTile;
    for (auto row = lo / kColumns; row <= hi / kColumns; ++row) {
      auto& slot = slots_[row / kRows];
      if (!slot.serial) continue;
      const auto x0 = row == lo / kColumns ? lo % kColumns : 0u;
      const auto x1 = row == hi / kColumns ? hi % kColumns : kColumns - 1;
      slot.rows[row % kRows] |= std::uint16_t((2u << x1) - (1u << x0));
    }
  }

  Upload Begin(std::uint32_t base, std::uint64_t image_serial) {
    Upload upload;
    if (base != kBase && base != kBase + kSize) return upload;
    auto& slot = slots_[(base - kBase) / kSize];
    if (slot.serial && image_serial == slot.serial) {
      std::uint32_t count = 0;
      for (auto row : slot.rows) count += std::popcount(row);
      if (count && count <= kMaxTiles) {
        upload.runs.reserve(count);
        for (std::uint32_t y = 0; y < kRows; ++y) {
          std::uint32_t row = slot.rows[y];
          while (row) {
            const auto x = std::uint32_t(std::countr_zero(row));
            const auto length = std::uint32_t(std::countr_one(row >> x));
            upload.runs.push_back({x, y, length, upload.bytes});
            upload.bytes += length * kHostTile;
            row &= ~(((1u << length) - 1u) << x);
          }
        }
      }
    }
    // Subsequent invalidations accrue separately even while this copy records.
    slot.rows.fill(0);
    upload.serial = ++slot.serial;
    return upload;
  }

 private:
  struct Slot {
    std::uint64_t serial = 0;
    std::array<std::uint16_t, kRows> rows{};
  };
  Slot slots_[2];
};

}  // namespace rex::gpu::vulkan::atlas_tiles
