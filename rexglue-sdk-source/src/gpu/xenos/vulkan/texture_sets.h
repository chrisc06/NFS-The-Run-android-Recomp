#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace rex::gpu::vulkan {

// Cache immutable sets for one submission. Image contents may change without
// a descriptor change. The caller still resolves the current views, acquires
// samplers, transitions resources and binds the returned set on every draw.
template <typename Layout, typename Info, typename Set>
class TextureSetCache {
 public:
  struct Entry {
    std::uint64_t submission{};
    Layout layout{};
    std::vector<Info> images;
    std::vector<Info> samplers;
    Set set{};
  };

  void Reset() {
    for (auto& entry : entries_) entry.set = {};
  }

  Entry& Lookup(std::uint64_t submission, Layout layout, const Info* images,
                std::size_t image_count, const Info* samplers, std::size_t sampler_count) {
    // The fingerprint selects a candidate. Compare every live field below.
    std::uint64_t hash = std::hash<Layout>{}(layout);
    if (image_count) {
      hash = hash * 31 + std::hash<decltype(images->imageView)>{}(images->imageView);
      hash = hash * 31 +
             std::hash<decltype(images->imageView)>{}(images[image_count - 1].imageView);
    }
    if (sampler_count) {
      hash = hash * 31 + std::hash<decltype(samplers->sampler)>{}(samplers->sampler);
    }
    auto& entry = entries_[(hash * 0x9E3779B97F4A7C15ull) >> 57];
    if (entry.set && entry.submission == submission && entry.layout == layout &&
        entry.images.size() == image_count && entry.samplers.size() == sampler_count) {
      bool match = true;
      for (std::size_t i = 0; i < image_count; ++i) {
        if (entry.images[i].imageView != images[i].imageView ||
            entry.images[i].imageLayout != images[i].imageLayout) {
          match = false;
          break;
        }
      }
      for (std::size_t i = 0; match && i < sampler_count; ++i) {
        match = entry.samplers[i].sampler == samplers[i].sampler;
      }
      if (match) return entry;
    }
    // Leave the entry unavailable until the Vulkan update succeeds.
    entry.set = {};
    entry.submission = submission;
    entry.layout = layout;
    entry.images.clear();
    entry.samplers.clear();
    if (image_count) entry.images.assign(images, images + image_count);
    if (sampler_count) entry.samplers.assign(samplers, samplers + sampler_count);
    return entry;
  }

 private:
  std::array<Entry, 128> entries_{};
};

}  // namespace rex::gpu::vulkan
