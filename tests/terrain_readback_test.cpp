#include "../rexglue-sdk-source/src/base/terrain_readback_gate.h"

#include <cassert>
#include <chrono>
#include <future>
#include <thread>

using namespace std::chrono_literals;
using rex::detail::TerrainPhysicalBase;
using rex::detail::TerrainReadbackGate;

static_assert(TerrainPhysicalBase(0xEE6C7000) == 0x0E6C8000);
static_assert(TerrainPhysicalBase(0xAE6C8000) == 0x0E6C8000);
static_assert(TerrainPhysicalBase(0xCE6C8000) == 0x0E6C8000);

int main() {
  TerrainReadbackGate map, other;
  std::uint8_t bytes[] = {7, 9};
  assert(map.Read(bytes) == 7);
  map.Begin();
  map.Begin();
  std::promise<void> started[2];
  auto reader = [&](int index) {
    started[index].set_value();
    return map.Read(bytes + index);
  };
  auto first = std::async(std::launch::async, reader, 0);
  auto second = std::async(std::launch::async, reader, 1);
  for (auto& signal : started) {
    assert(signal.get_future().wait_for(2s) == std::future_status::ready);
  }
  assert(other.Read(bytes) == 7);
  bytes[0] = 12;
  map.Finish();
  assert(first.wait_for(10ms) == std::future_status::timeout);
  assert(second.wait_for(10ms) == std::future_status::timeout);
  bytes[1] = 31;
  map.Finish();
  assert(first.wait_for(2s) == std::future_status::ready);
  assert(second.wait_for(2s) == std::future_status::ready);
  assert(first.get() == 12 && second.get() == 31);

  // The density copy may finish before the corresponding size map. A
  // placement decision must not release a reader of the previous size byte.
  TerrainReadbackGate density, size;
  std::uint8_t density_byte = 0, size_byte = 255;
  density.Begin();
  size.Begin();
  density_byte = 1;
  density.Finish();
  std::promise<void> placed;
  auto plant = std::async(std::launch::async, [&] {
    if (!density.Read(&density_byte)) return std::uint8_t{0};
    placed.set_value();
    return size.Read(&size_byte);
  });
  assert(placed.get_future().wait_for(2s) == std::future_status::ready);
  assert(plant.wait_for(10ms) == std::future_status::timeout);
  size_byte = 48;
  size.Finish();
  assert(plant.wait_for(2s) == std::future_status::ready);
  assert(plant.get() == 48);

  // A failed enqueue cancels the pending write without replacing the bytes.
  map.Begin();
  map.Finish();
  assert(map.Read(bytes + 1) == 31);
}
