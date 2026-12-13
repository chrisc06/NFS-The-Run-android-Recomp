#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/linear_outputs.h"

#include <cassert>
#include <cstdio>
#include <initializer_list>

using rex::gpu::vulkan::CanSkipOutputGamma;

int main() {
  // Check all possible output masks and target formats in both storage modes.
  for (unsigned written = 0; written < 16; ++written) {
    for (unsigned gamma = 0; gamma < 16; ++gamma) {
      for (bool unorm16 : {false, true}) {
        unsigned reads = 0;
        bool skip = CanSkipOutputGamma(written, unorm16, [&](unsigned i) {
          assert(i < 4 && (written & (1u << i)));
          ++reads;
          return (gamma & (1u << i)) != 0;
        });
        const unsigned flags = unorm16 ? 0 : gamma;
        assert(skip == (written && !(flags & written)));
        if (!written || unorm16) assert(!reads);
      }
    }
  }
  // An unknown output layout must retain dynamic gamma selection.
  assert(!CanSkipOutputGamma(0x10, true, [](unsigned) { return false; }));
  std::puts("512 output combinations and invalid layout passed");
}
