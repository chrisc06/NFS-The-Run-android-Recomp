# Building The Run

I use a Windows x64 machine for both builds. A short checkout path helps with the longer CMake filenames. Run the commands from the repository root in PowerShell.

## What you need

- Git, Python 3.10 or newer, CMake 3.25 or newer and Ninja on `PATH`.
- The Windows x64 [ReXGlue 0.13.1 toolkit](https://github.com/rexglue/rexglue-sdk/releases/tag/v0.13.1). Keep its DLLs beside `rexglue.exe`. The toolkit generates C++ on the PC. The modified runtime that ships with the port is in [rexglue-sdk-source](../rexglue-sdk-source).
- An extracted Xbox 360 copy of *Need for Speed: The Run*. The version I tested is the European release, title ID `4541094A`, media ID `264F3B05`. The generator checks the four executables before it runs. Other releases may place the same functions at different addresses.

Put these files and folders from your own copy in `pc/assets`. The test build uses just the logo movie.

```text
pc/assets/
    Default.xex
    Engine.BuildInfo.xex
    NFS.Main.xex
    NFS.Splash.xex
    NxeArt
    Data/
    Scripts/
    Movies/LOGOS.wmv
```

## Generate the game code once

```powershell
python tools/dependencies.py
python tools/generate.py --rexglue "C:\tools\rexglue\bin\rexglue.exe"
python android-game/deploy.py
```

Change the example path to your copy of the toolkit. The source ZIP and a normal clone both include the [17 pinned libraries](../tools/dependencies.json), SIMDe's nested munit test library and the [SDL Android event fix](../tools/sdl-android.patch). The first command checks the source folders and SDL fix offline. If you have an older clone with separate Git checkouts inside the dependency folders, back those up outside the project before updating.

The [optional Vulkan tests](../experiments/notes.md) are separate patches. Leave them unapplied for the normal build.

The second command generates four modules in `pc/generated`. The [partition maps](../tools/partitions) keep functions in the same files across builds. The script then applies [the port's fixes](../tools/guest.patch) and verifies each edited C++ file. The PC build runs that check again after code generation. If a file has unexpected edits, save your changes and move `pc/generated` aside before regenerating.

The last command checks the game data locally. On my copy it finds 141 files totaling about 8 GB. It only contacts a device when you supply `--install` and a serial.

## Android

I used JDK 25, Android SDK Platform `android-37.0`, Build Tools `36.0.0`, Platform Tools and NDK `29.0.14206865`. Set `JAVA_HOME` and `ANDROID_HOME` to the JDK and Android SDK directories. The build looks under `ANDROID_HOME\ndk` unless you set `ANDROID_NDK_HOME`.

The APK targets ARM64 phones running Android 13 or later with Vulkan 1.1. I've tested the opening on a Find X10. Check the phone's page size first.

```powershell
$adb = Join-Path $env:ANDROID_HOME 'platform-tools\adb.exe'
& $adb devices
$serial = 'replace-with-your-device-serial'
& $adb -s $serial shell getconf PAGESIZE
```

For `4096`, run `.\build-android.ps1 -Variant 4k`. For `16384`, run `.\build-android.ps1 -Variant 16k`. The script defaults to two compiler jobs. Use `-Jobs 4` if you have memory to spare.

The script compiles the native modules, builds the Java activity, checks the ARM64 imports and signs a debug APK under `android-game/out`. It uses your local Android debug keystore and creates one if needed. The APK contains the recompiled code. The game data is transferred separately.

```powershell
python android-game/deploy.py --install --serial $serial
```

Keep the phone unlocked during the first install. The installer opens the app to create its folders, stops it, syncs the selected files and launches it again. It picks the APK for your phone's page size. If you built with experimental `-Thin`, also pass `--thin` to the installer.

## PC comparison

Use an x64 Visual Studio developer shell with the Windows SDK and Clang on `PATH`. I used Clang 21.1.8. These commands build against the included runtime so the Vulkan changes are available on PC too.

```powershell
$sdk = (Resolve-Path .\rexglue-sdk-source).Path.Replace('\', '/')
Set-Location pc
cmake --preset win-amd64 "-DREXSDK_DIR=$sdk" -DREXGLUE_BUILD_TESTS=OFF -DREXGLUE_ENABLE_TRACY=OFF
cmake --build --preset win-amd64-release --parallel 4
.\play.cmd
```

[play.cmd](../pc/play.cmd) starts the Release build in a 1280 by 720 window with the Vulkan settings used for the lighting tests. You start with your own profile. The test saves and shader caches stay local.

The PC launcher now waits for current 64 by 64 vegetation masks before the game places plants. Other small textures still use deferred copies. The trace reports matching copies as `VK TERRAIN maps`. To compare with the previous PC behavior, change `--gpu.vulkan.sync_terrain_masks=true` to `false` in the launch command. The wait can cost several milliseconds per frame on PC. Android can queue those same maps and wait only when the game reads them.

## Preparing pipelines as levels load

Android records the Vulkan pipelines used in each numbered level. On a later launch it still translates known shader variants at startup. Pipelines used in the menus or in more than one level stay in the startup batch. When the game opens a level's main bundle, a background worker builds the pipelines seen only in that level. A draw can take a queued job or wait for that specific pipeline if compilation is already in progress.

The first visit teaches the cache. The game can still hitch when it needs a new pipeline. The index is local to the app and each rendering path has its own file. Multiple races can use the same bundle. This is a way to move compilation away from gameplay. It doesn't make a fully compiled frame cheaper.

You can optionally include compatible pipeline descriptions and guest shaders from your own PC runs. Close the PC test build first so its cache has finished writing. Use one or more local `shaders/shareable` directories containing the matching `.xsh` and `.fbo.vk.xpso` pair. Run this from the repository root before packaging Android. The output folder must be new.

```powershell
python -m pip install xxhash
python tools/merge_shader_seed.py --out android-game/out/shader-seed 'path/to/shaders/shareable'
```

The phone checks the records and merges compatible additions in memory. Keep the seed local with your other generated game data. The build works without it. Device-specific Vulkan driver cache blobs aren't portable.

For a comparison, start the app from a stopped state. `--ez levelPreload false` restores the usual startup batch. The Android trace includes `VK SEED` counts and `VK LEVEL` lines for the learned index, queued work, successful builds and failures. The standalone [worker tests](../tests/level_warmup_test.cpp) can run without the game.

### Checking CPU use on the Find X10

The front end spends much of its CPU time in two image transforms inside `83198108`. On Android ARM64, [the generator](../tools/block_vectors.py) converts these two straight-line blocks to NEON and checks for saturation at the end of each block. PC builds keep the generated instructions. The [vector test](../tests/block_vectors_test.cpp) checks arithmetic limits, variable shifts, byte ordering and overlapping source and destination registers. Compare time in the menu separately from race performance.

The game polls a completion counter while the GPU works. The ARM64 build keeps the first 32 checks fast. If the counter stays unchanged, the worker sleeps briefly between checks. Progress resets the delay. The game still checks for completion and timeouts on every pass.

For a comparison, cold-start with `--ez paceCounterWait false`. Use the same race and keep terrain synchronization enabled in both runs. Compare JobManager3 CPU time, frame times and thermal status after the phone has cooled. The delay is enabled by default only on the Find X10.

A second wait at `82FB05DC` checks how many workers have finished. On the Find X10 it sleeps for 25 microseconds after 128 unchanged polls. Cold-start with `--ez paceWorkerBarrier false` to test the original loop. This switch is independent of `paceCounterWait`.

The Find X10 also pauses for 25 microseconds after 32 consecutive empty searches within 250 microseconds at `82CDD1A8`. Each search checks all three queues before it counts as empty. A successful search or a change of waiter resets the count. Cold-start with `--ez paceEmptyJobs false` to disable this pause alone. Compare Main XThread CPU time and displayed frame intervals on the same road. The [job wait test](../tests/job_wait_test.cpp) checks the timing and reset rules without a game dump.

The Find X10 uses a faster aligned copy loop at `82D51580`. It copies complete 128-byte groups in order, preserving cache-line clears, overlapping reads and the final eight Xbox vector registers. Unaligned tails still run the translated code. Cold-start with `--ez copyBlocks false` to compare with the original loop. Run the [copy test](../tests/copy_blocks_test.cpp) on ARM64 to include the final vector register checks.

The Find X10 skips GPU timestamps during normal play. Frame counts still appear in `VK FRAME`. For GPU timings, cold-start with `--ez skipGpuTimers false` or enable `--ez profilePasses true`. A zero in `VK TIMING batches` means the interval has no GPU measurements. Run `python android-game/compare_frames.py trace.txt` to compare similar draw counts. It reports overall FPS from total swaps and elapsed time in each group, and shows `n/a` for missing GPU timings.

With `--ez profileCpu true`, Android also logs `VK SHADERS`. Run `python android-game/compare_frames.py trace.txt` to see what percentage of recorded draws with a pixel shader used each shortcut. The columns count unsigned sampling, linear outputs and omitted alpha-to-mask checks. One draw may use several shortcuts. These percentages count draws, so a full-screen effect and a small object carry the same weight.

Cold-start the Find X10 with `--ez plainSamples true` to test a shorter pixel shader for unsigned textures. The default is off. Each draw must use fractional sampling and unsigned channels for every texture the pixel shader references. Mixed signs, gamma decoding, integer formats and memory exports keep the original path. Compare the same stretch of road with the flag off and on, checking foliage edges, lighting and text as well as frame times. The [format test](../tests/plain_samples_test.cpp) checks how the renderer chooses the shader.

On the Find X10, cold-start with `--ez linearOutputs true` to test simpler pixel shaders. The default is off. When none of a shader's outputs needs gamma conversion, Vulkan can write the biased color directly. If even one output needs conversion, the shader keeps the original per-target checks. This leaves lighting, resolution and alpha testing unchanged. The [output test](../tests/linear_outputs_test.cpp) covers all 512 combinations of output masks, formats and storage modes.

The first visit with this option can compile new pipelines. Compare warmed runs on the same road, with the same profiling options. Disabled shader variants stay in the disk cache and are skipped during preload. The `linearLights` setting controls a separate part of the engine.

To try the shorter job search on the Find X10, cold-start with `--ez jobSearch true`. The default is off. At `82DB9260` the game looks for work in a table of 256 slots followed by 16 blocks. The replacement reads the same pairs, checks their worker flags and compares priorities. It keeps the original search for other layouts. Job claiming, retrying and the delay after repeated misses are unchanged.

Run [job_search_test.cpp](../tests/job_search_test.cpp) with Clang to check the table boundaries, worker masks and tie rules. Compare job thread CPU time, thermal status and steady driving on the same road. Keep `reuseIndexBindings` off for the first comparison so the two changes can be measured separately.

### Finding where shader exports spend CPU time

Start Android with `--ez profileExports true` or PC with `--gpu.vulkan.profile_exports=true`. Run `python android-game/compare_frames.py trace.txt` on the captured log. This option is off by default and works with GPU timestamps disabled.

The `VK EXPORT_STAGES` rows measure elapsed time on the rendering thread inside the existing export timer. In the report, pipeline covers pipeline cache finalization, record covers command replay and closing the Vulkan command buffer, submit includes acquiring the queue, and fence covers blocking Vulkan fence calls. Recording can include draws from earlier in the frame. The total also includes staging, bookkeeping and other work. It excludes later work on the completion thread. The four columns are parts of the total and can overlap with the older `VK EXPORT wait_us` measurement.

Compare similar draw counts on the same road. Each column uses the total time divided by the number of frames in that group. The report skips intervals with no swaps or fewer than 500 draws per frame. A PC run using blocking readbacks can spend much longer waiting for fences than a phone using the queued path.

### Testing Vulkan index buffer reuse

Cold-start Android with `--ez reuseIndexBindings true` or set `NFS_REUSE_INDEX_BINDINGS=1` before starting the PC build. Both builds default to the original behavior. The test binds a compatible buffer at offset zero and selects the starting element on each draw. A new command buffer, a different buffer or a change of index width requires a fresh bind.

Look for `VK INDEX` beside `VK FRAME` in the trace. The reused count measures skipped binding commands. Compare frame times on the same road, with the same resolution and a similar draw count. Check cars, road edges and vegetation for changes.

### Reading Android thermal reports

With `ANDROID_HOME` set, run `python android-game/thermal_report.py --serial SERIAL` for one reading. Add `--watch` to sample a running session. The helper only reports readings. It does not background the game or change thermal limits.

For a driving test, run `python android-game/race_capture.py CAPTURE_DIR --serial SERIAL --seconds 605` once the race is on screen. Use a new directory each time. This records the game surface’s presentation times and thermal readings together. Run the same command with just the directory to review it. Check the stage timer and the driving footage separately before drawing conclusions about game speed.

The output keeps the overall status and live CPU, GPU, SoC, skin and battery entries separate when available. Android allows [vendor thermal readings](https://source.android.com/docs/core/power/thermal-mitigation) to represent mitigation thresholds. Treat the reported values as device telemetry. They cannot establish an exact physical temperature or clock speed.

Add `--cpu-frequencies` to include `cpu_policy_khz`. The tool reads Linux `time_in_state` counters and averages the frequencies by time spent at each one. A single report takes an extra second. In watch mode the first reading is immediate. Its averages are `null` until the next sample. Unavailable or reset counters also produce `null`, and devices without CPU policies return an empty object. These averages cover the whole CPU cluster, including idle time and other apps. A lower average alone cannot prove thermal throttling.

### Checking grass placement on Android

The Find X10 queues the four 64 by 64 terrain maps that control grass placement. The game used to read the previous contents of a reused buffer, which could put grass across both lanes. The CPU waits for a pending copy when it samples either the density map that controls placement or the second map that controls plant size. Roadside vegetation stays enabled.

To check the copy ordering without installing the APK or starting a race, run the following from the repository root on Windows with the SDK and NDK set up as above.

```powershell
python tests/run_terrain_android.py --serial $serial android-game/out/TheRun-arm64-debug.apk
```

The [test](../tests/terrain_readback_android_test.cpp) links against the APK's own `librexbase.so`. Four readers check 8,388,608 bytes through three Xbox memory views while a second transfer is pending for each map. Expect zero mismatches. This checks the CPU side of the transfer. You still need a drive to check Vulkan output and plant positions.

The terrain texture compressor also declares a 1 MiB stream. When the shader pair, rectangle, constants and lookup table match a 64 by 64 block tile, Vulkan copies two 32 KiB bands before and after the draw. Other layouts keep the full snapshot. The [comparison test](../tests/terrain_atlas_test.cpp) checks the merged result against the full stream, including unrelated CPU writes.

For a comparison, cold-start with `--ez queueTerrainMasks false` to wait at each copy instead. Add `--ez batchGeometry false` to also turn off the Find X10's geometry batching. Keep `syncTerrainMasks` on and `hideScatteredMeshes` off. Check the centerline and shoulder at the start of Altamont Pass Rd. Disabling `syncTerrainMasks` can bring back the misplaced grass.

### Comparing depth clears on Android

The Find X10 profile renders a 1024 × 560 world view inside a 1024 × 576 frame. Each of the two 512-pixel halves spans 16 columns of the lighting grid. The profile also uses linear outdoor lighting and direct Vulkan clears for the game's depth rectangles. These defaults require both model `CPH2911` and device `OP6659L1`. The shortcut only handles whole tiles with a known shader and draw state. When a stencil-only clear would lose depth data, the renderer uses the original draw.

To compare the two paths, start with the game closed. Run the same route twice, changing `directClears` to `true` for the second run. Save the first trace before launching again.

```powershell
& $adb -s $serial shell am start -n local.nfs.run/.RunActivity --ez directClears false --ez profilePasses true
# After the run, while the game is still open
& $adb -s $serial pull /sdcard/Android/data/local.nfs.run/files/logs/trace.txt baseline.log
python tools/vulkan_passes.py --min-draws 1600 baseline.log
```

Compare similar camera angles, speeds and device temperatures. The draw filter selects busy batches and cannot identify a race by itself. `VK DIRECT_CLEAR` counts groups of 1,024 clears. For frame rate, divide the sum of `VK FRAME` swaps by the elapsed seconds for the same stretch of road. The pass profiler excludes work outside render passes.

`--ez smallShadows true` caps the three 1024-pixel world shadow maps at 512 pixels. `--ez smallWorld false` disables the smaller world view. `--ez engineTrace true` logs the view rectangle and tile count without changing either setting.

### Find X10 results

I launched the opening sequence three times with the same app data. A local PC seed supplied 155 more shaders and 174 more compatible pipeline descriptions than the phone had on disk. The first launch started with an empty level index. The next two runs built these batches when the game opened the New Jersey bundle (4000).

| Launch | Records at startup | Queued for the level | Built in background | Failed | Batch time |
| --- | ---: | ---: | ---: | ---: | ---: |
| First repeat | 221 | 192 | 192 | 0 | 26 ms |
| Second repeat | 251 | 222 | 222 | 0 | 264 ms |

The first repeat used the experimental 960 × 528 world buffer. The second used the normal 1280 × 704 buffer. The sets of pipelines differed, so the times aren't a comparison of the two resolutions. Both batches finished during loading. This verifies the preload path for the opening level. Other locations and the effect on frame pacing still need testing.

For a separate shadow test, the median frame rate on the opening road was 12.0 FPS with 1024-pixel shadow maps and 12.6 FPS with 512-pixel maps. These were different stretches of the getaway, including time stopped on the road. I wouldn't trade shadow detail for that result. The 960 × 528 experiment did switch the engine from two tiles to one, but parts of the picture were offset or repeated.

To check the preload, launch the same level twice without clearing app data. In the app's external files folder, look in `logs/trace.txt` for `VK LEVEL saved` on the first run. On the second, compare `deferred` at startup with the level's `queued`, `ready` and `failed` counts. A draw can take a job before the worker gets to it. In that case the background count can be lower than the queued count.

## Where the changes live

- [RunActivity.java](../android-game/RunActivity.java) handles touch input, the on-screen prompts and Android startup options. [main.cpp](../android-game/main.cpp) connects SDL to the game.
- [The game manifest](../pc/nfs_the_run_manifest.toml) lists the entry point, modules and jump addresses.
- [Vulkan rendering](../rexglue-sdk-source/src/gpu/xenos/vulkan) includes the GPU readback work. The queued readback path is enabled on the tested Find X10 model. Other devices use the original path by default. [The texture loader](../android-game/bc3_astc.comp) and [its build script](../android-game/build_bc3.py) are included with the compiled shader header.
- The runtime is based on [ReXGlue 0.13.1](https://github.com/rexglue/rexglue-sdk/tree/0834472ee354e10b90555019c89a921dc14369f0). See the [runtime license](../rexglue-sdk-source/LICENSE) and [third-party notices](../rexglue-sdk-source/docs/site/pages/appendix/third-party.md). The optional PowerPC test tool binaries from upstream are omitted.
