#include <cassert>
#include <cstdint>
#include <cstdio>
#include "../rexglue-sdk-source/src/gpu/xenos/vulkan/half_res_rate.h"

using rex::gpu::vulkan::half_res_rate::MatchesApprovedHalfResShader;
using rex::gpu::vulkan::half_res_rate::MatchesHalfRes64bppProbe;
using rex::gpu::vulkan::half_res_rate::PipelineSignature;
using rex::gpu::vulkan::half_res_rate::SkippedByDepthState;

int main() {
  PipelineSignature base{};
  base.depth_and_color_used = 0b00011u;  // c1 d1
  base.color_0_format = 5u;              // k_16_16_16_16
  base.samples = 2u;
  base.depth_test_enable = false;
  base.depth_compare_always = false;
  base.has_pixel_shader = true;
  base.ps_hash = 0x123456789ABCDEF0ull;

  // 1. Candidate c1 d1 64bpp 2x MSAA matches probe and flags depth-state skip.
  assert(MatchesHalfRes64bppProbe(base));
  assert(SkippedByDepthState(base));

  // 2. k_16_16_16_16_FLOAT (7) and 1x samples also match probe.
  {
    PipelineSignature s = base;
    s.color_0_format = 6u;  // RG16_FLOAT has only two channels.
    assert(!MatchesHalfRes64bppProbe(s));
    s.color_0_format = 7u;
    s.samples = 1u;
    s.depth_test_enable = true;
    s.depth_compare_always = true;
    assert(MatchesHalfRes64bppProbe(s));
    assert(SkippedByDepthState(s));
  }

  // 3. UI / RGBA8 (format 0) and color-only (c1 d0) must NOT match.
  {
    PipelineSignature ui = base;
    ui.color_0_format = 0u;
    assert(!MatchesHalfRes64bppProbe(ui));
    PipelineSignature c_only = base;
    c_only.depth_and_color_used = 0b00010u;
    assert(!MatchesHalfRes64bppProbe(c_only));
  }

  // 4. MRT (c4 d1) and depth-only (c0 d1) must NOT match.
  {
    PipelineSignature mrt = base;
    mrt.depth_and_color_used = 0b11111u;
    assert(!MatchesHalfRes64bppProbe(mrt));
    PipelineSignature d_only = base;
    d_only.depth_and_color_used = 0b00001u;
    assert(!MatchesHalfRes64bppProbe(d_only));
  }

  // 5. 4x MSAA, memexport, sample shading, override PS, or missing PS must NOT match.
  {
    PipelineSignature s4 = base;
    s4.samples = 4u;
    assert(!MatchesHalfRes64bppProbe(s4));
    PipelineSignature mx = base;
    mx.has_memexport = true;
    assert(!MatchesHalfRes64bppProbe(mx));
    PipelineSignature ss = base;
    ss.sample_shading_enable = true;
    assert(!MatchesHalfRes64bppProbe(ss));
    PipelineSignature ov = base;
    ov.has_override_ps = true;
    assert(!MatchesHalfRes64bppProbe(ov));
    PipelineSignature nps = base;
    nps.has_pixel_shader = false;
    assert(!MatchesHalfRes64bppProbe(nps));
  }

  // 6. Approved shader match requires non-zero exact hash AND probe guard.
  assert(!MatchesApprovedHalfResShader(base, 0));
  assert(!MatchesApprovedHalfResShader(base, 0xDEADBEEFull));
  assert(MatchesApprovedHalfResShader(base, base.ps_hash));
  {
    PipelineSignature bad = base;
    bad.color_0_format = 0u;
    assert(!MatchesApprovedHalfResShader(bad, base.ps_hash));
  }

  // 7. Depth-tested non-ALWAYS is NOT flagged as skipped by depth state.
  {
    PipelineSignature dt = base;
    dt.depth_test_enable = true;
    dt.depth_compare_always = false;
    assert(!SkippedByDepthState(dt));
  }

  std::printf("half_res_rate tests: 7/7 PASSED\n");
  return 0;
}
