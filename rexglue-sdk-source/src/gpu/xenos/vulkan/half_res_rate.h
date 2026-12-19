#pragma once

#include <cstdint>
#include <cstdlib>

namespace rex::gpu::vulkan::half_res_rate {

struct PipelineSignature {
  uint32_t depth_and_color_used = 0;  // RenderPassKey bit 0 = depth, bits 1..4 = color0..3.
  uint32_t color_0_format = 0;        // xenos::ColorRenderTargetFormat value.
  uint32_t samples = 1;               // VkSampleCountFlagBits (1, 2, 4, ...).
  bool depth_test_enable = false;
  bool depth_compare_always = false;
  bool sample_shading_enable = false;
  bool has_memexport = false;
  bool has_pixel_shader = false;
  bool has_override_ps = false;
  uint64_t ps_hash = 0;
};

inline bool ProbeEnabled() {
  static const bool enabled = [] {
    const char* flag = std::getenv("NFS_PROBE_HALF_RES_PASS");
    return flag && flag[0] == '1' && !flag[1];
  }();
  return enabled;
}

// The SDK values are checked at the pipeline creation site.
inline constexpr uint32_t kFixedRGBA16 = 5, kFloatRGBA16 = 7;

inline constexpr bool IsHalfRes64bppColorFormat(uint32_t color_0_format) {
  return color_0_format == kFixedRGBA16 || color_0_format == kFloatRGBA16;
}

// Candidate pipeline only. Extent and actual draw count are known at playback.
inline constexpr bool MatchesHalfRes64bppProbe(const PipelineSignature& sig) {
  if (!sig.has_pixel_shader || sig.has_override_ps || sig.has_memexport ||
      sig.sample_shading_enable) {
    return false;
  }
  if (sig.depth_and_color_used != 0b00011u) {
    return false;
  }
  if (!IsHalfRes64bppColorFormat(sig.color_0_format)) {
    return false;
  }
  return sig.samples == 1u || sig.samples == 2u;
}

// Returns true only when a pipeline matches an exact approved pixel-shader hash
// in addition to the strict 64 bpp c1 d1 guard. Passing target_ps_hash == 0 disables matching.
inline constexpr bool MatchesApprovedHalfResShader(const PipelineSignature& sig,
                                                   uint64_t target_ps_hash) {
  return target_ps_hash != 0 && sig.ps_hash == target_ps_hash && MatchesHalfRes64bppProbe(sig);
}

// True when existing pipeline_cache coarse shading skipped this pass due to depth state.
inline constexpr bool SkippedByDepthState(const PipelineSignature& sig) {
  return !sig.depth_test_enable || sig.depth_compare_always;
}

}  // namespace rex::gpu::vulkan::half_res_rate
