#include "../rexglue-sdk-source/src/base/terrain_readback_gate.h"
#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/export_batch.h"

#include <cassert>
#include <chrono>
#include <cstdint>
#include <deque>
#include <future>
#include <vector>

using namespace std::chrono_literals;
using namespace rex::gpu::vulkan::export_batch;

struct Job {
  unsigned address;
  bool terrain_map;
  unsigned fence = 0;
};

int main() {
  static_assert(!CanDefer(true, 0, 0, 1));
  static_assert(CanDefer(true, 13, 2, 3, true));
  static_assert(!CanDefer(true, 14, 2, 3, true));
  static_assert(!CanDefer(true, 0, 3, 3, true));

  constexpr unsigned map = 0x1000, pixel = 0x2000, marker = 0x3000;
  std::vector<Job> pending{{pixel, false}};
  std::deque<Job> worker;
  assert(!HasTerrain(pending));
  rex::detail::TerrainReadbackGate gate;
  std::uint8_t value = 7;
  gate.Begin();
  pending.push_back({map, true});
  std::promise<void> started;
  auto reader = std::async(std::launch::async, [&] {
    started.set_value();
    return gate.Read(&value);
  });
  assert(started.get_future().wait_for(2s) == std::future_status::ready);

  unsigned attempts = 0;
  const bool submitted = FlushForWait([&](bool& retry) {
    assert(HasTerrain(pending) && pending.size() == 2 && worker.empty());
    if (++attempts == 1) {
      retry = true;
      return false;
    }
    Publish(pending, worker, 42u);
    return true;
  });
  assert(submitted && attempts == 2 && pending.empty() && !HasTerrain(pending));
  worker.push_back({marker, false, 42});
  assert(worker.size() == 3 && worker[0].address == pixel && worker[1].address == map);
  assert(worker[1].terrain_map && worker[2].address == marker);
  for (const auto& job : worker) assert(job.fence == 42);
  assert(reader.wait_for(10ms) == std::future_status::timeout);

  // Two later writes reuse the map but fail to submit. Cancelling them must
  // leave the earlier worker-owned ticket intact, even on repeated cleanup.
  gate.Begin();
  gate.Begin();
  pending = {{map, true}, {pixel, false}, {map, true}};
  attempts = 0;
  const bool resubmitted = FlushForWait([&](bool& retry) {
    ++attempts;
    retry = false;
    return false;
  });
  assert(!resubmitted && attempts == 1 && HasTerrain(pending));
  unsigned cancelled = 0;
  auto finish = [&](unsigned address) {
    assert(address == map);
    ++cancelled;
    gate.Finish();
  };
  CancelUnsubmitted(pending, finish);
  CancelUnsubmitted(pending, finish);
  assert(pending.empty() && cancelled == 2 && worker.size() == 3);
  assert(reader.wait_for(10ms) == std::future_status::timeout);
  value = 31;
  gate.Finish();
  assert(reader.wait_for(2s) == std::future_status::ready);
  assert(reader.get() == 31);
}
