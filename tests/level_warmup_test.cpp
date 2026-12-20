// Standalone, from the repository root. No Vulkan SDK, device or game files needed.
// c++ -std=c++20 -pthread tests/level_warmup_test.cpp -o level_warmup_test
// MSVC Developer Prompt: cl /std:c++20 /EHsc tests\level_warmup_test.cpp

#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/level_warmup.h"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <memory>
#include <semaphore>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
namespace fs = std::filesystem;
using namespace std::chrono_literals;

#define CHECK(expr)                                                                           \
  do {                                                                                        \
    if (!(expr)) throw std::runtime_error("line " + std::to_string(__LINE__) + ": " #expr);   \
  } while (false)

struct Args {
  const int* pipeline;
};
using Warmup = rex::gpu::vulkan::LevelWarmup<Args>;
constexpr int first = 1, second = 2, third = 3;
constexpr std::uint32_t magic = 0x314C564C;

struct Scratch {
  fs::path directory = fs::current_path() /
                       ("level-warmup-" + std::to_string(std::chrono::steady_clock::now()
                                                             .time_since_epoch().count()));
  fs::path index = directory / "test.index";
  Scratch() { CHECK(fs::create_directory(directory)); }
  ~Scratch() {
    std::error_code ec;
    fs::remove(directory / "test.index.tmp", ec);
    fs::remove(index, ec);
    fs::remove(directory, ec);
  }
};

// Hold the driver callback at known points. Timeouts bound failures even when a test
// throws before releasing the worker.
struct Gate {
  std::binary_semaphore entered{0}, resume{0};
  std::atomic<bool> timed_out{false};
  void Pause() {
    entered.release();
    if (!resume.try_acquire_for(10s)) timed_out = true;
  }
  void Wait() { CHECK(entered.try_acquire_for(3s)); }
};

template <typename T>
void Write(std::ofstream& file, T value) {
  file.write(reinterpret_cast<const char*>(&value), sizeof(value));
  CHECK(file.good());
}

void Seed(const fs::path& path) {
  Warmup cold(path);
  CHECK(cold.level() == 0);
  CHECK(!cold.Defer(11, {&first}));
  cold.Start([](const Args&) { return true; });
  cold.Seen(40);  // Menu-only.
  cold.OnSwap(100);
  cold.Seen(11);
  cold.Seen(12);
  cold.Seen(13);
  cold.Seen(41);
  cold.Seen(42);
  cold.OnSwap(4000);
  cold.Seen(21);
  cold.Seen(41);  // Two numbered levels.
  cold.OnSwap(0);
  cold.Seen(42);  // A level followed by the menu, dirty at shutdown.
}

// Each batch owns its cache until its last draw waiter has been released.
// The opener runs on the worker, even when a draw has already claimed an entry.
void BatchLifetime() {
  Scratch temp;
  Seed(temp.index);
  std::vector<std::uint32_t> opened, closed, checkpoints;
  std::vector<int> calls;
  std::binary_semaphore done{0};
  const auto main_thread = std::this_thread::get_id();
  bool wrong_thread = false;
  {
    Warmup warm(temp.index);
    CHECK(warm.Defer(11, {&first}));
    CHECK(warm.Defer(12, {&second}));
    CHECK(warm.Defer(21, {&third}));
    warm.ClaimForDraw(&first);
    warm.StartBatches([&](std::uint32_t level, Warmup::AfterCreate& after_create) {
      wrong_thread |= main_thread == std::this_thread::get_id();
      opened.push_back(level);
      after_create = [&, level] { checkpoints.push_back(level); };
      auto owner = std::shared_ptr<int>(new int(0), [&, level](int* p) {
        delete p;
        closed.push_back(level);
        done.release();
      });
      return [&, owner](const Args& args) {
        ++*owner;
        calls.push_back(*args.pipeline);
        return true;
      };
    });
    warm.OnSwap(100);
    CHECK(done.try_acquire_for(3s));
    warm.OnSwap(4000);
    CHECK(done.try_acquire_for(3s));
  }
  CHECK(!wrong_thread);
  CHECK((opened == std::vector<std::uint32_t>{100, 4000}));
  CHECK(opened == closed);
  CHECK(checkpoints == opened);
  CHECK((calls == std::vector<int>{second, third}));
}

// A slow driver may still be compiling the first level when Android stops
// the process. A new level assignment must survive without a clean shutdown.
void IndexDuringBatch() {
  Scratch temp;
  Seed(temp.index);
  Gate a, b;
  Warmup warm(temp.index);
  CHECK(warm.Defer(11, {&first}));
  CHECK(warm.Defer(12, {&second}));
  warm.Start([&](const Args& args) {
    (args.pipeline == &first ? a : b).Pause();
    return true;
  });
  warm.OnSwap(100);
  a.Wait();
  warm.Seen(987);
  for (int i = 0; i < 60; ++i) warm.OnSwap(100);
  a.resume.release();
  b.Wait();
  Warmup reopened(temp.index);
  b.resume.release();
  CHECK(reopened.Defer(987, {&third}));
  CHECK(!a.timed_out && !b.timed_out);
}

void ColdToWarm() {
  Scratch temp;
  Seed(temp.index);
  std::vector<int> calls;
  std::binary_semaphore done{0};
  {
    Warmup warm(temp.index);
    for (auto hash : {40, 41, 42, 99}) CHECK(!warm.Defer(hash, {&third}));
    CHECK(warm.Defer(11, {&first}));
    CHECK(warm.Defer(21, {&second}));
    warm.Start([&](const Args& args) {
      calls.push_back(*args.pipeline);
      done.release();
      return true;
    });
    warm.OnSwap(100);
    CHECK(done.try_acquire_for(3s));
    warm.OnSwap(100);
    warm.OnSwap(4000);
    CHECK(done.try_acquire_for(3s));
    CHECK(warm.level() == 4000);
  }
  CHECK((calls == std::vector<int>{first, second}));
}

void InvalidIndexFallsBack() {
  Scratch temp;
  for (auto fault : {"magic", "count", "truncated", "level", "duplicate", "trailing"}) {
    const std::string kind(fault);
    std::ofstream out(temp.index, std::ios::binary | std::ios::trunc);
    Write(out, std::uint32_t(kind == "magic" ? 0 : magic));
    Write(out, std::uint32_t(kind == "count" ? 65537 : 2));
    Write(out, std::uint64_t(11));
    Write(out, std::uint32_t(100));
    Write(out, std::uint64_t(kind == "duplicate" ? 11 : 12));
    if (kind != "truncated") Write(out, std::uint32_t(kind == "level" ? 10000 : 100));
    if (kind == "trailing") out.put('x');
    out.close();
    CHECK(out.good());
    Warmup warm(temp.index);
    CHECK(!warm.Defer(11, {&first}));  // Even the valid prefix must be discarded.
    CHECK(!warm.Defer(12, {&second}));
  }
  Seed(temp.index);
  Warmup recovered(temp.index);
  CHECK(recovered.Defer(11, {&first}));
}

void PromotionAtCapacity() {
  Scratch temp;
  constexpr std::uint32_t limit = 65536;
  std::ofstream out(temp.index, std::ios::binary);
  Write(out, magic);
  Write(out, limit);
  for (std::uint64_t i = 1; i <= limit; ++i) {
    Write(out, i);
    Write(out, std::uint32_t(100));
  }
  out.close();
  CHECK(out.good());
  {
    Warmup full(temp.index);
    full.Start([](const Args&) { return true; });
    full.OnSwap(4000);
    full.Seen(11);
    full.Seen(limit + 1);
    for (int i = 0; i < 60; ++i) full.OnSwap(4000);
  }
  Warmup reopened(temp.index);
  CHECK(!reopened.Defer(11, {&first}));
  CHECK(reopened.Defer(12, {&second}));
  CHECK(!reopened.Defer(limit + 1, {&third}));
}

void DrawTakesPriority() {
  Scratch temp;
  Seed(temp.index);
  Gate a, c;
  std::vector<int> calls;
  {
    Warmup warm(temp.index);
    CHECK(warm.Defer(11, {&first}));
    CHECK(warm.Defer(12, {&second}));
    CHECK(warm.Defer(13, {&third}));
    warm.Start([&](const Args& args) {
      calls.push_back(*args.pipeline);
      if (args.pipeline == &first) a.Pause();
      if (args.pipeline == &third) c.Pause();
      return true;
    });
    warm.OnSwap(100);
    a.Wait();
    // The draw takes ownership of the queued second pipeline while the first is busy.
    warm.ClaimForDraw(&second);
    std::binary_semaphore started{0};
    auto draw = std::async(std::launch::async, [&] {
      started.release();
      warm.ClaimForDraw(&first);
    });
    CHECK(started.try_acquire_for(3s));
    CHECK(draw.wait_for(30ms) == std::future_status::timeout);
    a.resume.release();
    c.Wait();
    CHECK(draw.wait_for(3s) == std::future_status::ready);
    draw.get();
    c.resume.release();
  }
  CHECK(!a.timed_out && !c.timed_out);
  CHECK((calls == std::vector<int>{first, third}));
}

void CancelAndRevisit() {
  Scratch temp;
  Seed(temp.index);
  Gate a;
  std::binary_semaphore next{0};
  std::vector<int> calls;
  {
    Warmup warm(temp.index);
    CHECK(warm.Defer(11, {&first}));
    CHECK(warm.Defer(12, {&second}));
    CHECK(warm.Defer(21, {&third}));
    warm.Start([&](const Args& args) {
      calls.push_back(*args.pipeline);
      if (args.pipeline == &first) a.Pause();
      else next.release();
      return args.pipeline != &third;
    });
    warm.OnSwap(100);
    a.Wait();
    warm.OnSwap(4000);
    a.resume.release();
    CHECK(next.try_acquire_for(3s));
    warm.ClaimForDraw(&third);  // A driver failure must still release the waiter.
    warm.OnSwap(100);
    CHECK(next.try_acquire_for(3s));
  }
  CHECK(!a.timed_out);
  CHECK((calls == std::vector<int>{first, third, second}));
}

void ShutdownJoinsWorker() {
  Scratch temp;
  Seed(temp.index);
  Gate a;
  std::vector<int> calls;
  auto warm = std::make_unique<Warmup>(temp.index);
  CHECK(warm->Defer(11, {&first}));
  CHECK(warm->Defer(12, {&second}));
  warm->Start([&](const Args& args) {
    calls.push_back(*args.pipeline);
    if (args.pipeline == &first) a.Pause();
    return true;
  });
  warm->OnSwap(100);
  a.Wait();
  warm->Seen(999);
  std::binary_semaphore started{0};
  auto stop = std::async(std::launch::async, [cache = std::move(warm), &started]() mutable {
    started.release();
    cache.reset();
  });
  CHECK(started.try_acquire_for(3s));
  CHECK(stop.wait_for(30ms) == std::future_status::timeout);
  a.resume.release();
  CHECK(stop.wait_for(3s) == std::future_status::ready);
  stop.get();
  CHECK(!a.timed_out);
  CHECK((calls == std::vector<int>{first}));
  Warmup reopened(temp.index);
  CHECK(reopened.Defer(999, {&second}));
}
}  // namespace

int main() {
  try {
    ColdToWarm();
    IndexDuringBatch();
    BatchLifetime();
    InvalidIndexFallsBack();
    DrawTakesPriority();
    CancelAndRevisit();
    ShutdownJoinsWorker();
    PromotionAtCapacity();
    std::cout << "All eight level warmup tests passed.\n";
  } catch (const std::exception& e) {
    std::cerr << "Level warmup test failed at " << e.what() << '\n';
    return 1;
  }
}
