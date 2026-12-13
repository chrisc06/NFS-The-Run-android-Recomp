/**
 * @file        gpu/xenos/host/vulkan/vulkan_settings.h
 * @brief       Settings of the Vulkan driver
 *
 * @copyright   Copyright (c) 2026 Tom Clay <tomc@tctechstuff.com>
 *              All rights reserved.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#pragma once

#include <string>

#include <rex/platform.h>
#include <rex/setting.h>
#include <rex/types.h>

namespace rex::gpu::vulkan {

/** The Vulkan graphics driver owns one. */
class VulkanSettings : public SettingOwner {
 public:
  VulkanSettings() : SettingOwner("gpu.vulkan") {}

  REX_SETTING(i32, device, -1, "Physical device index, -1 selects automatically", Range{-1, 15},
              kInitOnly);
  REX_SETTING(bool, readback_resolve, false, "Read render to texture results on the CPU");
  REX_SETTING(i32, resolve_readback_limit, 0,
              "Maximum resolve size in bytes for CPU readback, zero allows all sizes",
              Range{0, 536870912});
  REX_SETTING(bool, resolve_readback_deferred, false,
              "In fast mode, mirror limited resolves on their next completed use without stalling");
  REX_SETTING(bool, trace_resolve_sizes, false, "Report sampled Vulkan resolve ranges");
  REX_SETTING(bool, readback_memexport, false,
              "Read data written by memory export in shaders on the CPU");
  REX_SETTING(bool, async_skip_incomplete_frames, true,
              "When async shader compilation is enabled, skip presenting frames that used "
              "placeholder pipelines to avoid visible flashing");
  REX_SETTING(bool, submit_on_primary_buffer_end, true,
              "Submit command buffer when PM4 primary buffer ends");
  REX_SETTING(bool, reuse_texture_sets, false,
              "Reuse exact texture and sampler descriptors within a Vulkan submission",
              kRequiresRestart);
  REX_SETTING(bool, dynamic_constants, false,
              "Reuse shader constant descriptors within a frame using dynamic uniform offsets",
              kRequiresRestart);
  REX_SETTING(bool, profile_exports, false,
              "Measure CPU time spent submitting and waiting inside shader exports", kRequiresRestart);
  REX_SETTING(bool, sync_terrain_masks, false,
              "Return current vegetation masks to The Run before CPU placement", kRequiresRestart);
#if defined(__ANDROID__)
  REX_SETTING(bool, queue_terrain_masks, false,
              "Wait for vegetation maps at the CPU read instead of each GPU copy", kRequiresRestart);
  REX_SETTING(bool, queue_transfer_exports, false,
              "Read back the Android vertex copy fallback on the completion worker", kRequiresRestart);
  REX_SETTING(bool, direct_depth_clears, false,
              "Use single-sample tile clears for The Run depth rectangles", kRequiresRestart);
  REX_SETTING(bool, specialize_plain_samples, false,
              "Specialize unsigned fractional pixel texture fetches", kRequiresRestart);
  REX_SETTING(bool, specialize_linear_outputs, false,
              "Skip gamma conversion code for linear pixel shader outputs", kRequiresRestart);
  REX_SETTING(bool, specialize_alpha_to_mask, false,
              "Omit unused alpha-to-coverage outputs in Android pixel shaders", kRequiresRestart);
  REX_SETTING(bool, queue_pixel_exports, false,
              "Copy The Run's 220 KiB pixel exports from completed submissions on the marker thread",
              kRequiresRestart);
  REX_SETTING(bool, profile_render_passes, false,
              "Periodically timestamp Vulkan rendering passes", kRequiresRestart);
  REX_SETTING(bool, mali_bc3_astc, false,
              "Experimental lossy ASTC conversion for large BC3 textures on Mali", kRequiresRestart);
#endif
  REX_SETTING(bool, tile_load_clears, false,
              "Use classic render pass load clears for exact transfer rectangles", kRequiresRestart);
  REX_SETTING(bool, queue_delta_exports, false,
              "Test fence-ordered readback of The Run's 1 MiB pixel export snapshots",
              kRequiresRestart);
  REX_SETTING(bool, batch_geometry, false,
              "Group disjoint geometry uploads before classic draw passes", kRequiresRestart);
  REX_SETTING(bool, bounded_classic_draws, false,
              "Restrict classic Vulkan draw passes to the accumulated scissor extent", kRequiresRestart);
  REX_SETTING(bool, dynamic_rendering, true,
              "Use VK_KHR_dynamic_rendering when the device supports it, render passes otherwise");
  REX_SETTING(i32, pipeline_creation_threads, -1,
              "Number of pipeline creation threads for async pipeline creation, -1 for auto",
              Range{-1, 32}, kRequiresRestart);
  REX_SETTING(bool, tessellation_wireframe, false, "Render tessellation as wireframe");
  REX_SETTING(bool, force_expand_point_sprites_in_vs, false,
              "Force point sprite expansion in the vertex shader, even when geometry shaders are "
              "available",
              kInitOnly);
  REX_SETTING(bool, force_expand_rectangle_lists_in_vs, false,
              "Force rectangle list expansion in the vertex shader, even when geometry shaders "
              "are available",
              kInitOnly);
  REX_SETTING(bool, force_convert_quad_lists_to_triangle_lists, false,
              "Force quad list conversion to triangle lists in primitive processing, even when "
              "geometry shaders are available",
              kInitOnly);
  REX_SETTING(std::string, render_target_path, "",
              "Render target implementation path, empty uses host framebuffers",
              Allowed("", "fbo", "fsi"), kInitOnly);
  REX_SETTING(bool, sparse_shared_memory, true, "Use sparse shared memory", kRequiresRestart);
  REX_SETTING(bool, cube_map_edge_filtering_off, false,
              "Sample cube maps without edge filtering across faces");
  REX_SETTING(bool, require_geometry_shader, !REX_PLATFORM_MAC,
              "Require geometryShader support, disable to allow the fallback primitive emulation "
              "paths",
              kInitOnly);
  REX_SETTING(bool, require_fill_mode_non_solid, !REX_PLATFORM_MAC,
              "Require fillModeNonSolid support, disable to allow the fallback to solid fill for "
              "line and point polygon modes",
              kInitOnly);
  REX_SETTING(bool, log_debug_messages, true, "Log Vulkan debug messages");
  REX_SETTING(bool, render_pass_clear, true, "Clear render pass during presentation");
  REX_SETTING(bool, allow_present_mode_immediate, true,
              "Allow immediate present mode (may tear). Also used with gpu.vsync when mailbox is "
              "unavailable. Disable it and mailbox to get blocking FIFO presentation");
  REX_SETTING(bool, allow_present_mode_mailbox, true,
              "Allow mailbox present mode (triple buffering)");
  REX_SETTING(bool, allow_present_mode_fifo_relaxed, true, "Allow FIFO relaxed present mode");
  REX_SETTING(bool, validation, false, "Enable Vulkan validation layers", kInitOnly);
  REX_SETTING(bool, prefer_geometry_shader, true,
              "Prefer physical devices supporting geometryShader when selecting automatically",
              kInitOnly);
  REX_SETTING(bool, prefer_fragment_stores_and_atomics, true,
              "Prefer physical devices supporting fragmentStoresAndAtomics when selecting "
              "automatically",
              kInitOnly);
  REX_SETTING(bool, prefer_vertex_pipeline_stores_and_atomics, true,
              "Prefer physical devices supporting vertexPipelineStoresAndAtomics when selecting "
              "automatically",
              kInitOnly);
  REX_SETTING(bool, prefer_fill_mode_non_solid, true,
              "Prefer physical devices supporting fillModeNonSolid when selecting automatically",
              kInitOnly);
};

}  // namespace rex::gpu::vulkan
