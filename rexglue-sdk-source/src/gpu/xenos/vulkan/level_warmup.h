#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace rex::gpu::vulkan {

// The command processor owns the index. The worker only receives snapshots and
// immutable creation arguments prepared by the existing cache validation path.
template <typename Args>
class LevelWarmup {
  using Index = std::unordered_map<uint64_t, uint32_t>;
  using Clock = std::chrono::steady_clock;
  static constexpr size_t kMaxEntries = 65536;
  static constexpr uint32_t kMagic = 0x314C564C;  // LVL1
 public:
  explicit LevelWarmup(std::filesystem::path path) : path_(std::move(path)) {
    std::ifstream in(path_, std::ios::binary);
    uint32_t magic, count;
    if (!Read(in, magic) || magic != kMagic || !Read(in, count) || count > kMaxEntries) return;
    Index loaded;
    for (uint32_t i = 0; i < count; ++i) {
      uint64_t hash;
      uint32_t level;
      if (!Read(in, hash) || !Read(in, level) || level > 9999 ||
          !loaded.emplace(hash, level).second) return;
    }
    if (in.peek() == EOF) index_.swap(loaded);
  }

  ~LevelWarmup() {
    if (!worker_.joinable()) return;
    {
      std::lock_guard lock(mutex_);
      stopping_ = true;
    }
    wake_.notify_all();
    worker_.join();
    if (dirty_) Save(index_);
  }

  bool Defer(uint64_t hash, const Args& args) {
    auto entry = index_.find(hash);
    if (entry == index_.end() || !entry->second) return false;
    batches_[entry->second].push_back(args);
    ++deferred_;
    return true;
  }

  using Create = std::function<bool(const Args&)>;
  using AfterCreate = std::function<void()>;
  using OpenBatch = std::function<Create(uint32_t, AfterCreate&)>;

  // Open the driver cache on the worker, before any pipeline is claimed.
  // Destroy it there too, after releasing the last draw waiter. A batch has
  // one owner, including when a level change cuts preparation short.
  void StartBatches(OpenBatch open) {
    open_batch_ = std::move(open);
    Start({});
  }

  void Start(std::function<bool(const Args&)> create) {
    std::fprintf(stderr, "VK LEVEL index=%zu deferred=%zu batches=%zu\n",
                 index_.size(), deferred_, batches_.size());
    worker_ = std::thread([this, create = std::move(create)] { Run(create); });
  }

  uint32_t level() const { return level_; }

  void Seen(uint64_t hash) {
    if (index_.size() >= kMaxEntries && !index_.contains(hash)) return;
    auto [it, added] = index_.try_emplace(hash, level_);
    if (added) {
      dirty_ = true;
    } else if (it->second && it->second != level_) {
      // Menu or multi-level use. Keep this one in the normal startup batch.
      it->second = 0;
      dirty_ = true;
    }
  }

  void OnSwap(uint32_t level) {
    const bool changed = level != level_;
    if (!changed && (!dirty_ || ++frames_ < 60)) return;
    level_ = level;
    frames_ = 0;
    Index snapshot;
    if (dirty_) snapshot = index_;
    {
      std::lock_guard lock(mutex_);
      if (dirty_) pending_.swap(snapshot);
      dirty_ = false;
      if (changed) {
        requested_ = level;
        ++generation_;
      }
    }
    wake_.notify_one();
  }

  // A draw takes precedence over queued work. Wait only for this exact
  // pipeline if the driver is already creating it, never for a whole batch.
  void ClaimForDraw(const void* pipeline) {
    std::unique_lock lock(mutex_);
    wake_.wait(lock, [&] { return busy_ != pipeline; });
    claimed_.insert(pipeline);
  }

 private:
  template <typename T>
  static bool Read(std::ifstream& in, T& value) {
    return bool(in.read(reinterpret_cast<char*>(&value), sizeof(value)));
  }

  void Save(const Index& index) {
    auto temp = path_;
    temp += ".tmp";
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    const auto write = [&out](auto value) {
      out.write(reinterpret_cast<const char*>(&value), sizeof(value));
    };
    write(kMagic);
    write(uint32_t(index.size()));
    for (const auto& [hash, level] : index) {
      write(hash);
      write(level);
    }
    out.close();
    std::error_code ec;
    if (out) std::filesystem::rename(temp, path_, ec);
    if (!out || ec) {
      std::filesystem::remove(temp, ec);
      std::fprintf(stderr, "VK LEVEL index save failed\n");
    } else {
      std::fprintf(stderr, "VK LEVEL saved=%zu\n", index.size());
    }
  }

  // A level batch can outlive a short session. Drain the newest index
  // between compilations, before claiming another pipeline. No draw waits
  // for file I/O, and only one worker may use the temporary file at a time.
  bool saving_index_ = false;
  void SavePending(std::unique_lock<std::mutex>& lock) {
    while (!saving_index_ && !pending_.empty()) {
      saving_index_ = true;
      Index snapshot;
      snapshot.swap(pending_);
      lock.unlock();
      Save(snapshot);
      snapshot.clear();
      lock.lock();
      saving_index_ = false;
    }
  }

  void Run(const Create& shared_create) {
    size_t processed = 0;
    for (;;) {
      std::unique_lock lock(mutex_);
      wake_.wait(lock, [&] {
        return stopping_ || (!saving_index_ && !pending_.empty()) || processed != generation_;
      });
      SavePending(lock);
      const bool stop = stopping_;
      const bool changed = processed != generation_;
      processed = generation_;
      const uint32_t id = requested_;
      lock.unlock();
      if (stop) return;
      if (!changed) continue;
      const auto batch = batches_.find(id);
      const auto start = Clock::now();
      size_t made = 0, failed = 0;
      const size_t count = batch == batches_.end() ? 0 : batch->second.size();
      AfterCreate after_create;
      auto create = count && open_batch_ ? open_batch_(id, after_create) : shared_create;
      std::fprintf(stderr, "VK LEVEL id=%u queued=%zu\n", id, count);
      if (count) {
        for (const auto& args : batch->second) {
          {
            std::unique_lock guard(mutex_);
            SavePending(guard);
            if (stopping_ || processed != generation_) break;
            if (!claimed_.insert(args.pipeline).second) continue;
            busy_ = args.pipeline;
          }
          if (create(args)) ++made;
          else ++failed;
          {
            std::lock_guard guard(mutex_);
            busy_ = nullptr;
          }
          wake_.notify_all();
          if (after_create) after_create();
        }
      }
      const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start);
      std::fprintf(stderr, "VK LEVEL id=%u ready=%zu failed=%zu ms=%lld\n",
                   id, made, failed, static_cast<long long>(ms.count()));
    }
  }

  OpenBatch open_batch_;
  const std::filesystem::path path_;
  Index index_;
  uint32_t level_ = 0, frames_ = 0;
  bool dirty_ = false;
  std::unordered_map<uint32_t, std::vector<Args>> batches_;
  size_t deferred_ = 0;
  std::mutex mutex_;
  std::condition_variable wake_;
  std::thread worker_;
  bool stopping_ = false;
  uint32_t requested_ = 0;
  size_t generation_ = 0;
  Index pending_;
  std::unordered_set<const void*> claimed_;
  const void* busy_ = nullptr;
};

}  // namespace rex::gpu::vulkan
