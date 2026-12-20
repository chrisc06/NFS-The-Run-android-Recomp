#pragma once

#include <vulkan/vulkan_core.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <utility>
#include <vector>

namespace rex::gpu::vulkan {

// One owner per warmup batch. All pipeline creation must finish before the
// owner is released. Only the warmup worker touches the per-level files.
class DriverCacheFile {
 public:
  DriverCacheFile(std::filesystem::path path, VkDevice device,
                  const VkPhysicalDeviceProperties& properties,
                  PFN_vkCreatePipelineCache create, PFN_vkGetPipelineCacheData read,
                  PFN_vkDestroyPipelineCache destroy)
      : path_(std::move(path)), device_(device), read_(read), destroy_(destroy) {
    if (!create || !read || !destroy) return;
    std::vector<char> initial;
    std::ifstream input(path_, std::ios::binary | std::ios::ate);
    const auto length = std::streamoff(input.tellg());
    if (length > std::streamoff(sizeof(VkPipelineCacheHeaderVersionOne)) &&
        length <= std::streamoff(kMaxBytes)) {
      initial.resize(static_cast<size_t>(length));
      input.seekg(0);
      if (input.read(initial.data(), length)) {
        VkPipelineCacheHeaderVersionOne header{};
        std::memcpy(&header, initial.data(), sizeof(header));
        if (header.headerSize == sizeof(header) &&
            header.headerVersion == VK_PIPELINE_CACHE_HEADER_VERSION_ONE &&
            header.vendorID == properties.vendorID && header.deviceID == properties.deviceID &&
            !std::memcmp(header.pipelineCacheUUID, properties.pipelineCacheUUID, VK_UUID_SIZE)) {
          loaded_ = initial.size();
        }
      }
    }
    VkPipelineCacheCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
    info.initialDataSize = loaded_;
    info.pInitialData = loaded_ ? initial.data() : nullptr;
    if (create(device_, &info, nullptr, &cache_) != VK_SUCCESS) {
      cache_ = VK_NULL_HANDLE;
      if (!loaded_) return;
      // A matching header does not guarantee that the payload is usable.
      loaded_ = info.initialDataSize = 0;
      info.pInitialData = nullptr;
      if (create(device_, &info, nullptr, &cache_) != VK_SUCCESS) cache_ = VK_NULL_HANDLE;
    }
  }

  DriverCacheFile(const DriverCacheFile&) = delete;
  DriverCacheFile& operator=(const DriverCacheFile&) = delete;

  ~DriverCacheFile() {
    if (!cache_) return;
    SaveOnce();
    destroy_(device_, cache_, nullptr);
  }

  // The legacy shared cache is snapshotted after startup and then reused
  // in memory. A split cache is saved at the end of its own batch.
  void SaveOnce() {
    if (!cache_ || saved_) return;
    saved_ = true;
    Save();
  }

  // Called on the split-cache worker after releasing the draw waiter.
  // Limit a long batch to one intermediate write. A completed batch can
  // still save further growth, and a failed checkpoint can be retried.
  using Clock = std::chrono::steady_clock;
  void Checkpoint(Clock::time_point now) {
    if (!cache_ || saved_ || checkpointed_ || now < checkpoint_at_) return;
    checkpointed_ = true;
    Save();
  }

  VkPipelineCache get() const { return cache_; }
  size_t loaded_bytes() const { return loaded_; }

 private:
  static constexpr size_t kMaxBytes = 128u << 20;

  void Save() {
    size_t bytes = 0;
    if (read_(device_, cache_, &bytes, nullptr) != VK_SUCCESS ||
        bytes <= sizeof(VkPipelineCacheHeaderVersionOne) || bytes <= std::max(loaded_, persisted_)) {
      return;
    }
    if (bytes > kMaxBytes) {
      std::fprintf(stderr, "VK CACHE oversized=%zu file=%s\n", bytes, path_.filename().string().c_str());
      return;
    }
    std::vector<char> data(bytes);
    if (read_(device_, cache_, &bytes, data.data()) != VK_SUCCESS ||
        bytes != data.size()) {
      return;
    }
    auto tmp = path_;
    tmp += ".tmp";
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    out.write(data.data(), static_cast<std::streamsize>(bytes));
    out.close();
    std::error_code ec;
    if (out) std::filesystem::rename(tmp, path_, ec);
    if (!out || ec) {
      std::filesystem::remove(tmp, ec);
      std::fprintf(stderr, "VK CACHE write_failed file=%s\n", path_.filename().string().c_str());
    } else {
      persisted_ = bytes;
      std::fprintf(stderr, "VK CACHE saved=%zu file=%s\n", bytes, path_.filename().string().c_str());
    }
  }

  std::filesystem::path path_;
  VkDevice device_;
  PFN_vkGetPipelineCacheData read_;
  PFN_vkDestroyPipelineCache destroy_;
  VkPipelineCache cache_ = VK_NULL_HANDLE;
  size_t loaded_ = 0;
  size_t persisted_ = 0;
  bool saved_ = false, checkpointed_ = false;
  const Clock::time_point checkpoint_at_ = Clock::now() + std::chrono::seconds(10);
};

}  // namespace rex::gpu::vulkan
