#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/plain_samples.h"

#include <array>
#include <cassert>
#include <cstdio>

using rex::gpu::vulkan::CanUsePlainSamples;

struct Binding {
  unsigned fetch_constant;
};
struct Fetch {
  enum class Type { kInvalidTexture, kInvalidVertex, kTexture, kVertex };
  Type type = Type::kTexture;
  unsigned num_format = 0;
  unsigned dword_0 = 2;
};

int main() {
  std::array<Fetch, 32> registers{};
  std::array<Binding, 3> bindings{{{0}, {31}, {0}}};
  unsigned reads = 0;
  auto read = [&](unsigned i) {
    ++reads;
    return registers.at(i);
  };
  assert(!CanUsePlainSamples(std::array<Binding, 0>{}, read));
  assert(CanUsePlainSamples(bindings, read));
  assert(reads == 2);

  for (unsigned type = 0; type < 4; ++type) {
    for (unsigned integer = 0; integer < 2; ++integer) {
      for (unsigned signs = 0; signs < 256; ++signs) {
        // Both slot 31 and other bits in the first register word are significant
        // edge cases. Only the eight sign bits select the channel conversions.
        registers[31] = {Fetch::Type(type), integer, 0xFFFFFC00u | (signs << 2) | type};
        assert(CanUsePlainSamples(bindings, read) == (type == 2 && !integer && !signs));
      }
    }
  }
  registers[31] = {};
  registers[0].num_format = 1;
  assert(!CanUsePlainSamples(bindings, read));
  registers[0].num_format = 0;
  registers[7].dword_0 |= 0xCu;  // Unbound gamma texture.
  assert(CanUsePlainSamples(bindings, read));
  bindings[2].fetch_constant = 32;
  assert(!CanUsePlainSamples(bindings, read));
  std::puts("2048 fetch formats, slot changes and duplicate bindings passed");
}
