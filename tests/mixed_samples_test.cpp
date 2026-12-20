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

  // Every nonempty mask, with each supported swizzled sign byte. Include
  // duplicate bindings and exercise the boundary between fixed and dynamic.
  registers = {};
  std::array<Binding, 12> slots{};
  for (unsigned i = 0; i < 11; ++i) slots[i] = {i};
  slots[11] = {2};
  registers[10].num_format = 1;
  unsigned signs = 0;
  auto fixed = [&] {
    return ClassifyFixedSigns(slots, read, [&](unsigned, Fetch) { return signs; });
  };
  for (auto value : FixedSigns::kSigns) {
    signs = value;
    for (unsigned mask = 1; mask <= FixedSigns::kMask; ++mask) {
      for (unsigned i = 0; i < 10; ++i) {
        registers[i].dword_0 = mask & (1u << i) ? 6 : 2;
      }
      const unsigned key = fixed();
      assert(key && key < 4096);
      for (unsigned i = 0; i < 10; ++i) {
        assert(FixedSigns::Decode(key, i) == (mask & (1u << i) ? signs : 0));
      }
      assert(!FixedSigns::Decode(key, 10) && !FixedSigns::Decode(key, 32));
    }
  }
  for (signs = 0; signs <= 255; ++signs) {
    assert(bool(fixed()) == (signs == 0x55 || signs == 0xAA || signs == 0x3F || signs == 0xFF));
  }
  signs = 0x55;
  assert(!ClassifyFixedSigns(slots, read, [](unsigned i, Fetch) { return i ? 0x55 : 0xAA; }));
  registers[9].num_format = 1;
  assert(!fixed());
  registers[9] = {Fetch::Type::kInvalidTexture};
  assert(!fixed());
  registers[9] = {};
  slots[11] = {32};
  assert(!fixed());
  assert(!ClassifyFixedSigns(std::array<Binding, 0>{}, read, [](unsigned, Fetch) { return 0; }));
}
