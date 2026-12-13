#include "../pc/src/job_wait.h"

#include <cassert>
#include <chrono>

int main() {
  using namespace std::chrono_literals;
  nfs::JobWait wait;
  nfs::JobWait::Clock::time_point time{};
  auto poll = [&](unsigned id, bool worked = false) {
    return wait.ShouldPause(id, worked, [&] { return time; });
  };
  auto burst = [&](unsigned id) {
    for (int i = 0; i < 31; ++i) assert(!poll(id));
  };

  burst(1);
  assert(!poll(1, true));  // Even the last poll can find a job.
  burst(1);
  burst(2);  // History is specific to the waiter.
  time += 250us;
  assert(poll(2));
  burst(2);
  time += 251us;
  assert(!poll(2));
  burst(2);
  assert(poll(2));
  burst(2);
  assert(poll(2));
}
