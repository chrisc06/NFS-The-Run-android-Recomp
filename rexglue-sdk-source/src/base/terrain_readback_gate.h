#pragma once

#include <condition_variable>
#include <cstdint>
#include <mutex>

namespace rex::detail {

// The E0000000 guest view starts one Xbox page into physical memory.
// This is independent of whether the host mapping or generated code adds it.
constexpr std::uint32_t TerrainPhysicalBase(std::uint32_t guest_base) {
  return (guest_base & 0x1FFFFFFFu) + (guest_base >= 0xE0000000u ? 4096u : 0u);
}

// Mark a transfer before submitting it. The completion worker publishes the
// bytes before retiring the transfer, even when multiple writes are queued.
class TerrainReadbackGate {
 public:
  void Begin() {
    std::lock_guard lock(mutex_);
    ++pending_;
  }

  void Finish() {
    {
      std::lock_guard lock(mutex_);
      if (--pending_) return;
    }
    ready_.notify_all();
  }

  std::uint8_t Read(const volatile std::uint8_t* source) {
    std::unique_lock lock(mutex_);
    ready_.wait(lock, [this] { return pending_ == 0; });
    // Keep the lock through the load so a new transfer cannot race the read.
    return *source;
  }

 private:
  std::mutex mutex_;
  std::condition_variable ready_;
  unsigned pending_ = 0;
};

}  // namespace rex::detail
