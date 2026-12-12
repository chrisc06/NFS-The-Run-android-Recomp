#include "../pc/src/direct_moves.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

using nfs::streaming::canMoveDirect;
static_assert(canMoveDirect(0xA0000000, 0, 0x1000, 0x1000, 0x40000));
static_assert(canMoveDirect(0xC0000000, 0x1000, 0x101000, 0x100000, 0x40000));
static_assert(canMoveDirect(0xE0000000, 0, 0x1FCFF000, 0x1000, 0x40000));
static_assert(!canMoveDirect(0xE0000000, 0, 0x1FD00000, 0x1000, 0x40000));
static_assert(!canMoveDirect(0xBFFF0000, 0, 0xF000, 0x2000, 0x40000));
static_assert(!canMoveDirect(0xA0000000, 0x1000, 0, 0x1000, 0x40000));
static_assert(!canMoveDirect(0xA0000000, 0x1000, 0x2000, 0x2000, 0x40000));
static_assert(!canMoveDirect(0xA0000000, 0x1000, 0x1000, 0x1000, 0x40000));
static_assert(!canMoveDirect(0xA0000000, 0, 0x10000, 0, 0x40000));
static_assert(!canMoveDirect(0xC0000000, 0x1000, 0x200000, 0x101000, 0x40000));
static_assert(!canMoveDirect(0xA0000000, 0, 0x10000, 0x1000, 0x80000));
static_assert(!canMoveDirect(0xA0000000, 0, 0x10000, 0x1040, 0x40000));
static_assert(!canMoveDirect(0x90000000, 0, 0x10000, 0x1000, 0x40000));
static_assert(!canMoveDirect(0xFFFFF000, 0, 0x10000, 0x1000, 0x40000));

int main() {
    constexpr uint32_t chunk = 0x40000, pages = 1024;
    std::vector<unsigned char> original(pages*4096), scratch(chunk), single, staged;
    std::mt19937 rnd(704);
    for (auto& b : original) b = static_cast<unsigned char>(rnd());
    unsigned checked = 0;
    for (int n=0; n<1200; ++n) {
        const uint32_t bytes = (1 + rnd() % 256) * 4096;
        const uint32_t src = (rnd() % (pages - bytes / 4096)) * 4096;
        const uint32_t dst = (rnd() % (pages - bytes / 4096)) * 4096;
        if (!canMoveDirect(0xA0000000, dst, src, bytes, chunk)) continue;
        assert(dst + bytes <= src && bytes / 64 <= 16384);
        single = staged = original;
        for (uint32_t off=0; off<bytes; off+=chunk) {
            const uint32_t size = std::min(bytes - off,chunk);
            std::memcpy(scratch.data(),staged.data()+src+off,size);
            std::memcpy(staged.data()+dst+off,scratch.data(),size);
        }
        std::memcpy(single.data()+dst,single.data()+src,bytes);
        assert(single==staged);
        ++checked;
    }
    assert(checked>300);
    std::printf("14 boundary checks and %u disjoint copy comparisons passed\n", checked);
}
