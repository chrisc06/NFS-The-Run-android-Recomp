#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/android_hud.h"

#include <cassert>
#include <thread>
#include <vector>

namespace hud = rex::gpu::vulkan::hud;

int main() {
  assert(hud::Snapshot() == 0);
  hud::frames.fetch_add(30);
  {
    hud::ShaderWork startup;
    std::vector<std::thread> workers;
    for (int i = 0; i < 4; ++i) {
      workers.emplace_back([] {
        for (int j = 0; j < 1000; ++j) {
          hud::ShaderWork pipeline;
          assert(((hud::Snapshot() >> 32) & 0xffffu) >= 2);
        }
      });
    }
    for (auto& worker : workers) worker.join();
    // The startup scope is still active after the individual pipelines finish.
    assert(hud::Snapshot() == ((4000ull << 48) | (1ull << 32) | 30));
  }
  assert(hud::Snapshot() == ((4001ull << 48) | 30));
  // A short compile must change the snapshot even if no poll sees it active.
  hud::shaders.store(0xffff0000u);
  const auto before = hud::Snapshot();
  { hud::ShaderWork brief; }
  assert(before != hud::Snapshot() && hud::Snapshot() == 30);
}
