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

  // A failed enqueue cancels the pending write without replacing the bytes.
  map.Begin();
  map.Finish();
  assert(map.Read(bytes + 1) == 31);
}
