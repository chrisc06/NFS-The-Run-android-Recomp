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
