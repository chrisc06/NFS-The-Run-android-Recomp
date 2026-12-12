# Android renderer experiments

These are independent comparisons against the default build. Apply one patch in a clean source tree before running the [normal Android build](../docs/build.md#android). Reverse it with the same command plus `-R` before testing another. None is needed for the regular APK.

| Patch command from the project root | What it tests |
|---|---|
| `git apply experiments/stencil-coverage.patch` | Track which stencil bits might be nonzero in each tile. Launch with `--ez sparseStencil true --ez profilePasses true`. The Find X10 reported zero skipped draws across 208 groups of 1,024 transfer batches on the way through the opening getaway. |
| `git apply experiments/export-delta.patch` | Compare deferred GPU readback of a particular export with the synchronous path. Launch with `--ez queueDeltas true`. This patch also includes the menu heading detector used in that run. |
| `git apply --directory=rexglue-sdk-source experiments/rex014-gpu.patch` | Test selected GPU changes from [ReXGlue 0.14.0](https://github.com/rexglue/rexglue-sdk/releases/tag/v0.14.0) on the current runtime. This leaves the rest of the SDK at the port's existing revision. |

The first two patches add standalone C++17 tests in `tests/stencil_coverage_test.cpp` and `tests/export_delta_test.cpp`, respectively. Compile and run the matching file with assertions enabled.

In the stencil trial, 28 high-draw samples had a median of 312 stencil draws. The passes containing them took a median of 12.66 ms, including the other work in those passes. The car was stationary for much of the test. Use a matched driving route for FPS comparisons.
