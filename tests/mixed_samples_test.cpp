#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/plain_samples.h"

#include <array>
#include <cassert>
#include <cstdint>

using namespace rex::gpu::vulkan;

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
  std::array<Binding, 13> bindings{};
  for (unsigned i = 0; i < 12; ++i) bindings[i] = {i};
  bindings[12] = {0};
  unsigned reads = 0;
  auto read = [&](unsigned i) {
    ++reads;
    return registers.at(i);
  };

  for (unsigned eligible = 0; eligible < 4096; ++eligible) {
    for (unsigned i = 0; i < 12; ++i) {
      registers[i].num_format = !(eligible & (1u << i));
    }
    reads = 0;
    auto plan = ClassifyPlainSamples(bindings, read, true);
    assert(reads == 12);
    assert(plan.all == (eligible == 4095));
    assert(plan.mask == (plan.all ? 0 : eligible));
    assert(CanUsePlainSamples(bindings, read) == plan.all);
    PlainSlotPattern pattern;
    assert(pattern.Select(eligible) == eligible);
    if (!eligible) continue;
    for (unsigned later = 0; later < 4096; ++later) {
      const auto choice = pattern.Select(later);
      assert(choice == ((later & eligible) == eligible ? eligible : 0));
    }
  }

  std::array<Binding, 4> sparse{{{0}, {11}, {12}, {31}}};
  for (unsigned type = 0; type < 4; ++type) {
    for (unsigned integer = 0; integer < 2; ++integer) {
      for (unsigned signs = 0; signs < 256; ++signs) {
        registers[11] = {Fetch::Type(type), integer, 0xFFFFFC00u | (signs << 2) | type};
        auto plan = ClassifyPlainSamples(sparse, read, true);
        assert(plan.all == (type == 2 && !integer && !signs));
        assert(plan.mask == (type == 2 && !plan.all ? 1u : 0u));
      }
    }
  }
  registers[11] = {};
  registers[31].num_format = 1;
  assert(ClassifyPlainSamples(sparse, read, true).mask == 0x801u);
  sparse[3] = {32};
  auto invalid = ClassifyPlainSamples(sparse, read, true);
  assert(!invalid.all && !invalid.mask);
  auto empty = ClassifyPlainSamples(std::array<Binding, 0>{}, read, true);
  assert(!empty.all && !empty.mask);
}
