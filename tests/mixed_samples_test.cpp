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

// A duplicate fetch slot can still have multiple independent samplers.
enum class Op { kTextureFetch, kGetTextureComputedLOD };
enum class Shape { k2D, kCube };
enum class Dimension { k2DOrStacked, k3D };
enum class Filter { kPoint, kLinear, kUseFetchConst, kInvalid };
enum class Aniso { kDisabled, kEnabled, kUseFetchConst };
struct Sampling {
  Filter min_filter = Filter::kUseFetchConst, mag_filter = Filter::kUseFetchConst;
  Aniso aniso_filter = Aniso::kUseFetchConst;
  bool use_computed_lod = true;
};
struct SampleBinding {
  unsigned fetch_constant = 0;
  struct {
    Op opcode = Op::kTextureFetch;
    Shape dimension = Shape::k2D;
    Sampling attributes;
  } fetch_instr;
};
struct SampleFetch : Fetch {
  Dimension dimension = Dimension::k2DOrStacked;
  bool stacked = false;
  unsigned base_address = 1, mip_address = 0, mip_min_level = 0, mip_max_level = 0;
  Aniso aniso_filter = Aniso::kDisabled;
  Filter min_filter = Filter::kLinear, mag_filter = Filter::kLinear;
};

static void TestSingleMip() {
  std::array<SampleBinding, 2> bindings{};
  SampleFetch f;
  auto read = [&](unsigned slot) { assert(slot == 0); return f; };
  auto eligible = [&] { return CanUseSingleMip(bindings, read); };
  assert(!CanUseSingleMip(std::array<SampleBinding, 0>{}, read));
  assert(eligible());
  auto& second = bindings.back().fetch_instr;
  for (auto lo : {Filter::kPoint, Filter::kLinear, Filter::kUseFetchConst, Filter::kInvalid}) {
    for (auto hi : {Filter::kPoint, Filter::kLinear, Filter::kUseFetchConst, Filter::kInvalid}) {
      second.attributes.min_filter = lo;
      second.attributes.mag_filter = hi;
      const auto a = lo == Filter::kUseFetchConst ? f.min_filter : lo;
      const auto b = hi == Filter::kUseFetchConst ? f.mag_filter : hi;
      assert(eligible() == (a == b && a != Filter::kInvalid));
    }
  }
  second.attributes = {};
  f.aniso_filter = Aniso::kEnabled;
  assert(!eligible());
  f.aniso_filter = Aniso::kDisabled;
  second.attributes.aniso_filter = Aniso::kEnabled;
  assert(!eligible());
  second.attributes.use_computed_lod = false;
  assert(eligible());
  second.attributes = {};
  for (unsigned page : {0u, 1u, 0x20000u, 0x20001u}) {
    f.mip_address = page;
    for (unsigned i = 0; i < 256; ++i) {
      f.mip_min_level = i >> 4;
      f.mip_max_level = i & 15;
      assert(eligible() == (!(page & 0x1FFFF) || !i));
    }
  }
  f = {};
  f.stacked = true;
  assert(!eligible());
  f = {};
  f.base_address = 0x20000;
  assert(!eligible());
  f = {};
  f.type = Fetch::Type::kInvalidTexture;
  assert(!eligible());
  f = {};
  f.dimension = Dimension::k3D;
  assert(!eligible());
  f = {};
  second.dimension = Shape::kCube;
  assert(!eligible());
  second = {};
  second.opcode = Op::kGetTextureComputedLOD;
  assert(!eligible());
  second = {};
  bindings.back().fetch_constant = 32;
  assert(!eligible());
}

int main() {
  TestSingleMip();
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
