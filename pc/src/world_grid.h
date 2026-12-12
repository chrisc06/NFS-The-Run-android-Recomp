#pragma once

#if defined(__ANDROID__)
#include <cstdio>
#include <cstdlib>
#include <cstring>
#endif

namespace nfs::lighting {
// The guest allocates space for a 40 x 22 grid, then addresses one cell per
// 32 x 32 screen region. Keep the allocation and all array bases unchanged.
struct Grid {
    unsigned width, height;

    // Eight overscan rows above and below the visible surface.
    constexpr unsigned displayHeight() const { return height + 16; }
    constexpr unsigned columns() const { return (width + 31) / 32; }
    constexpr unsigned rows() const { return (height + 31) / 32; }
    constexpr unsigned cells() const { return columns() * rows(); }
    constexpr unsigned vertices() const { return cells() * 3; }
    constexpr unsigned indexBytes() const { return cells() * 4; }
};

inline constexpr Grid stock{1280, 704};
inline constexpr Grid mobile{1024, 560};
static_assert(stock.cells() == 880 && mobile.cells() <= stock.cells());
static_assert(mobile.displayHeight() == 576 && mobile.columns() == 32 && mobile.rows() == 18);

inline const Grid& grid() {
#if defined(__ANDROID__)
    static const bool small = [] {
        const char* mode = std::getenv("NFS_ENGINE_SMALL_WORLD");
        return mode && !std::strcmp(mode, "1");
    }();
    if (small) return mobile;
#endif
    return stock;
}
}  // namespace nfs::lighting
