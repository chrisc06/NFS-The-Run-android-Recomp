# Android renderer experiments

These are independent comparisons against the default build. Apply one patch in a clean source tree before running the [normal Android build](../docs/build.md#android). Reverse it with the same command plus `-R` before testing another. None is needed for the regular APK.

| Patch command from the project root | What it tests |
|---|---|
| `git apply experiments/stencil-coverage.patch` | Track which stencil bits might be nonzero in each tile. Launch with `--ez sparseStencil true --ez profilePasses true`. The Find X10 reported zero skipped draws across 208 groups of 1,024 transfer batches on the way through the opening getaway. |
| `git apply experiments/menu-heading.patch` | Test whether checking both edges of an orange menu title reduces false positives from restaurant lights. |
| `git apply --directory=rexglue-sdk-source experiments/rex014-gpu.patch` | Test selected GPU changes from [ReXGlue 0.14.0](https://github.com/rexglue/rexglue-sdk/releases/tag/v0.14.0) on the current runtime. This leaves the rest of the SDK at the port's existing revision. |

The stencil patch adds `tests/stencil_coverage_test.cpp`. The export merge test in `tests/export_delta_test.cpp` is part of the regular tree. Compile either as a standalone C++17 program.

In the stencil trial, 28 high-draw samples had a median of 312 stencil draws. The passes containing them took a median of 12.66 ms, including the other work in those passes. The car was stationary for much of the test. Use a matched driving route for FPS comparisons.

## Pixel readback comparison

On the tested Find X10, the normal build queues the 1 MiB pixel export and merges changed words after the GPU signals completion. Set `--ez queueDeltas false` on a fresh launch for the synchronous comparison. Other devices can opt in with `--ez queueDeltas true`. Leave geometry batching and pass profiling off when comparing the two runs.

Check `VK ASYNC` for the number of queued snapshots and time spent waiting for buffer reuse or worker completion. Compare those waits with `VK EXPORT wait_us`. The totals cover one reporting interval, so divide by the corresponding `VK FRAME swaps` count for per-frame values. GPU and CPU timings overlap.

## Vertex copy readback comparison

Use `--ez queueTransfers false` on a fresh Find X10 launch to restore the synchronous copy path. Other Android devices can opt in with `--ez queueTransfers true`. This switch only affects the vertex copy shader handled by the Android fallback. Leave `queueDeltas` unchanged when comparing runs.

`VK TRANSFERS` reports how many copies ran and how many used the queue. `transfer_us` includes the cost of submitting those copies and waiting for staging space. Do not add it to `reuse_us` or GPU time. The worker logs the first completed copy and every 1,024th one after that. Compare sections with similar draw counts and copies per frame, excluding stopped cars and loading screens.

## Direct buffer moves on the Find X10

On a fresh launch, pass `--ez directMoves true` to try the game's existing single-draw copy routine for eligible relocations. The switch is off by default. It leaves the render size, lighting settings and pixel readback path unchanged.

The relocation caller normally uses a 256 KiB scratch buffer. Only downward, page-aligned, nonoverlapping moves of up to 1 MiB within one physical memory view can take the shortcut. The Vulkan fallback accepts the larger copy draws during the experiment. Check `ENGINE direct_moves` for the first three eligible moves and every 128th thereafter. Compare `MALI COPY gpu` addresses and byte counts between launches.

The first 16 KiB move on the Find X10 took one GPU copy with the switch on and two with it off. Both short Altamont Pass driving samples ran near 30 FPS and showed incorrect vegetation. Neither timed window contained a queued vertex copy. Use a section with active transfers and comparable shader caches to measure any speedup. Run `tests/direct_moves_test.cpp` as a standalone C++17 test for range checks and byte comparisons.

## Grass covering the road

On a fresh Android launch, use `--ez hideScatteredMeshes true` to skip the terrain scatter draw. The option defaults to off. It overrides the loaded draw flag for that branch only and leaves the settings object, terrain generation, and render resolution alone. A regular cold start restores the original behavior.

On Altamont Pass Rd, toggling this branch removed the grass covering the road while the larger roadside trees stayed visible. The workaround also hides correctly placed scattered vegetation. Incorrect colors and block patterns on the hills remain. The engine's debug mask display was already off.

The Find X10 rendered 180 frames in 6.007 seconds after a checkpoint reset with the workaround and 180 in 6.012 seconds with normal drawing. These were short coasting samples at 960 x 544. They do not predict frame rates across the race.

## Altamont terrain colors on Mali

The terrain compression shader reads 4 by 4 groups of texels and exports 16 bytes for each output fragment. On the Find X10, a 64 by 64 pass typically changed only 2,048 of the expected 8,192 eight-byte chunks. Replacing the address calculation moved the gaps without filling them.

The Android Vulkan backend now requests a 1 by 1 fragment size and full sample shading for this single-sample shader on supported Mali devices. The original shader and its address calculation stay intact. The test combined both settings, so their individual effects are unknown.

On Altamont Pass Rd the median rose to 8,192 changed chunks across 58 samples. The hills lost their rainbow patches with scatter drawing still enabled. Grass still appeared in the road. The optional scatter workaround above remains available.

The diagnostic run recorded 522 swaps in 22.171 seconds of driving at 960 x 544 with a 960 x 528 world view. That works out to 23.54 FPS for this stretch. It was a visual check with an unmatched driving route and gives no measure of a speedup.
