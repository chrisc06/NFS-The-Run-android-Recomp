@echo off
setlocal
if not exist "%~dp0assets\Default.xex" (
  echo Missing pc\assets. See docs\build.md.
  exit /b 1
)
cd /d "%~dp0out\build\win-amd64\Release" || exit /b 1
set "NFS_TEST_EMPTY_CONTEXT=1"
set "NFS_TEST_MAIN_INPUT="
set "NFS_TEST_START_TRIGGER="
start "" "nfs_the_run.exe" "--title.game_root=%~dp0assets" --gpu.driver=vulkan --gpu.vulkan.readback_memexport=true --gpu.xenos.readback_memexport_fast=false --gpu.xenos.async_shader_compilation=false --gpu.vulkan.pipeline_creation_threads=4 --gpu.vulkan.async_skip_incomplete_frames=false --hid.sdl.background_events=true --runtime.ignore_thread_affinities=true --ui.fullscreen=false --ui.window_width=1280 --ui.window_height=720 --gpu.xenos.readback_resolve=fast --gpu.vulkan.resolve_readback_limit=65536 --gpu.vulkan.resolve_readback_deferred=true --gpu.vulkan.sync_terrain_masks=true
