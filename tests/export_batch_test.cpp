#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/export_batch.h"

#include <array>
#include <cassert>
#include <deque>
#include <vector>

using namespace rex::gpu::vulkan::export_batch;

struct Job {
  unsigned submission, fence, sequence;
};

int main() {
  static_assert(CanDefer(false, 0, 0, 1));
  static_assert(!CanDefer(true, 0, 0, 1));
  static_assert(!CanDefer(false, 0, 1, 1));
  static_assert(!CanDefer(false, 0, 4, 3));
  static_assert(CanDefer(false, 13, 1, 3));
  static_assert(!CanDefer(false, 14, 1, 3));
  unsigned calls = 0;
  assert(FlushForWait([&](bool& retry) {
    retry = true;
    return ++calls == 2;
  }));
  assert(calls == 2);
  calls = 0;
  assert(!FlushForWait([&](bool& retry) {
    retry = true;
    ++calls;
    return false;
  }));
  assert(calls == 2);
  calls = 0;
  assert(!FlushForWait([&](bool& retry) {
    retry = false;
    ++calls;
    return false;
  }));
  assert(calls == 1);
  calls = 0;
  assert(FlushForWait([&](bool&) { return ++calls == 1; }));
  assert(calls == 1);

  std::array<unsigned, 8> pixel{};
  std::array<unsigned, 16> transfer{};
  std::vector<Job> pending;
  std::deque<Job> worker;
  unsigned submission = 1, pixels = 0, transfers = 0;
  for (unsigned i = 0; i < 1000; ++i) {
    const bool terrain = i % 43 == 42;
    const bool copy = terrain || (i / 35) % 3 || i % 5 == 0;
    auto* slots = copy ? transfer.data() : pixel.data();
    const auto size = copy ? transfer.size() : pixel.size();
    unsigned& cursor = copy ? transfers : pixels;
    assert(slots[cursor % size] < submission);
    slots[cursor++ % size] = submission;
    Job job{submission, 0, i};
    if (CanDefer(terrain, pending.size(), slots[cursor % size], submission)) {
      pending.push_back(job);
      assert(!terrain);
    } else {
      // Unsubmitted jobs must remain private if the first submit fails.
      assert(worker.size() + pending.size() == i);
      Publish(pending, worker, 10 + submission);
      job.fence = 10 + submission++;
      worker.push_back(job);
      assert(worker.size() == i + 1);
    }
  }
  Publish(pending, worker, 10 + submission);
  assert(pending.empty() && worker.size() == 1000);
  unsigned prev = 0;
  for (unsigned i = 0; i < worker.size(); ++i) {
    const auto& job = worker[i];
    assert(job.sequence == i && job.submission >= prev);
    assert(job.fence == 10 + job.submission);
    prev = job.submission;
  }
}
