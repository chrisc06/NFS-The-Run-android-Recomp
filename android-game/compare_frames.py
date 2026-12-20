from pathlib import Path
import re
from statistics import median


def samples_by_draws(text):
    """Keep complete frame reports even when GPU timestamp queries are off."""
    samples = {}
    for frame, timing in re.findall(r"^VK FRAME ([^\n]+)\nVK TIMING ([^\n]+)\n", text, re.M):
        v = {k: int(val) for k, val in re.findall(r"(\w+)=(\d+)", frame + " " + timing)}
        n = v.get("swaps", 0)
        if not n or not v.get("ms") or "draws" not in v:
            continue
        band = (v["draws"] // n // 250) * 250
        if band < 500:
            continue
        gpu_ms = v["gpu_us"] / 1000 / n if v.get("batches") and "gpu_us" in v else None
        samples.setdefault(band, []).append((n, v["ms"], gpu_ms, v.get("tile_clears", 0) / n))
    return samples


def export_stages(text):
    """Report CPU time per presented frame, including intervals without GPU timestamps."""
    totals = {}
    fields = ("swaps", "draws", "total_us", "pipeline_us", "record_us", "submit_us",
              "fence_us", "submits", "waits")
    for line in text.splitlines():
        if not line.startswith("VK EXPORT_STAGES "):
            continue
        v = {k: int(val) for k, val in re.findall(r"(\w+)=(\d+)", line)}
        if not all(k in v for k in fields) or not v["swaps"]:
            continue
        band = v["draws"] // v["swaps"] // 250 * 250
        if band < 500:
            continue
        group = totals.setdefault(band, dict.fromkeys(fields, 0))
        for key in fields:
            group[key] += v[key]
    return totals


def cpu_usage(text):
    """Sum process and render command CPU time for comparable draw counts."""
    totals = {}
    for line in text.splitlines(keepends=True):
        if not line.startswith("VK CPU ") or not line.endswith("\n"):
            continue
        fields = dict(re.findall(r"(\w+)=(\d+)", line))
        names = ("ms", "swaps", "draws", "process_ms", "command_ms")
        if not all(name in fields for name in names):
            continue
        elapsed, swaps, draws, process, command = (int(fields[name]) for name in names)
        if not elapsed or not swaps or draws < 500 * swaps:
            continue
        band = draws // swaps // 250 * 250
        group = totals.setdefault(band, [0] * 5)
        for i, count in enumerate((elapsed, swaps, process, command, draws)):
            group[i] += count
    return totals


def match_cpu(left, right):
    """Match frame weights in each common 250-draw band across two drive logs."""
    groups = [cpu_usage(text) for text in (left, right)]
    shared = groups[0].keys() & groups[1].keys()
    weights = {band: min(group[band][1] for group in groups) for band in sorted(shared)}
    count = sum(weights.values())
    if not count:
        return []
    results = []
    for group in groups:
        elapsed = process = command = draws = 0.0
        for band, weight in weights.items():
            ms, frames, proc, cmd, calls = group[band]
            scale = weight / frames
            elapsed += ms * scale
            process += proc * scale
            command += cmd * scale
            draws += calls * scale
        total = sum(row[1] for row in group.values())
        results.append((count, total, draws / count, 1000 * count / elapsed,
                        process / count, command / count, 1000 * command / draws))
    return results


def compare_cpu(paths):
    results = match_cpu(*(Path(path).read_text(errors="replace") for path in paths))
    if not results:
        print("No matching CPU samples. Capture both drives with profileCpu enabled.")
        return
    print("Matched by draw count only. Use recordings of the same route.")
    print("path  matched/eligible  draws/frame  fps  process_ms/frame  command_ms/frame  command_ms/1k_draws")
    for path, (n, total, draws, fps, process, command, per_k) in zip(paths, results):
        print(path, f"{n}/{total}", f"{draws:.1f}", f"{fps:.2f}", f"{process:.2f}",
              f"{command:.3f}", f"{per_k:.3f}")


def shader_usage(text):
    """Keep distinct trace formats separate so missing counters never imply zero hits."""
    totals = {}
    for line in text.splitlines(keepends=True):
        if not line.startswith("VK SHADERS "):
            continue
        row = re.fullmatch(r"VK SHADERS swaps=(\d+) draws=(\d+) pixel=(\d+) "
                           r"plain=(\d+) linear=(\d+) no_mask=(\d+)"
                           r"(?: mixed=(\d+) slots=(\d+)(?: fixed=(\d+)"
                           r"(?: single_mip=(\d+))?)?)?\r?\n", line)
        if not row:
            continue
        swaps, draws, pixel, plain, linear, no_mask, mixed, slots, fixed, mip = (
            int(value) if value is not None else None for value in row.groups())
        # Plain, mixed and fixed are exclusive. Single-mip can overlap any of them.
        if (not swaps or not pixel or pixel > draws or draws < 500 * swaps
                or max(linear, no_mask, mip or 0) > pixel
                or plain + (mixed or 0) + (fixed or 0) > pixel
                or (mixed is not None and not mixed <= slots <= 12 * mixed)):
            continue
        band = draws // swaps // 250 * 250
        counters = [pixel, plain, linear, no_mask]
        counters.extend(n for n in (mixed, slots, fixed, mip) if n is not None)
        group = totals.setdefault((len(counters), band), [0] * len(counters))
        for i, count in enumerate(counters):
            group[i] += count
    return totals


def descriptor_usage(text):
    """Count complete descriptor reports from either PC or Android by draw load."""
    totals = {}
    seen = set()
    frame = None
    for line in text.splitlines(keepends=True):
        if line.startswith("VK FRAME "):
            frame = None
            seen.clear()
            fields = dict(re.findall(r"(\w+)=(\d+)", line))
            if not all(name in fields for name in ("ms", "swaps", "draws")):
                continue
            ms, swaps, draws = (int(fields[name]) for name in ("ms", "swaps", "draws"))
            if swaps and ms and draws >= 500 * swaps:
                frame = (draws // swaps // 250 * 250, swaps, ms)
            continue
        if not frame or not line.endswith("\n"):
            continue
        result = re.fullmatch(r"VK (CONSTANTS|TEXTURES) requests=(\d+) reused=(\d+) writes=(\d+)",
                              line.rstrip())
        if not result or result[1] in seen:
            continue
        kind = result[1]
        requests, reused, writes = map(int, result.groups()[1:])
        if not requests or reused + writes != requests:
            continue
        seen.add(kind)
        band, swaps, ms = frame
        group = totals.setdefault((band, kind), [0] * 5)
        for i, count in enumerate((swaps, ms, requests, reused, writes)):
            group[i] += count
    return totals


# Compare similar draw counts only. Counts cannot identify scenes by themselves.
def report(path):
    text = Path(path).read_text(errors="replace")
    samples = samples_by_draws(text)
    print(path, "draws/frame  samples  median_fps  batch_ms/frame  clears/frame  overall_fps  timed_samples")
    for band, rows in sorted(samples.items()):
        if len(rows) < 4:
            continue
        swaps, elapsed, gpu, clears = zip(*rows)
        timed = [ms for ms in gpu if ms is not None]
        fps = median(n * 1000 / ms for n, ms in zip(swaps, elapsed))
        print(f"{band}-{band + 249}", len(rows), round(fps, 2),
              round(median(timed), 2) if timed else "n/a", round(median(clears), 2),
              round(sum(swaps) * 1000 / sum(elapsed), 2), len(timed))

    stages = export_stages(text)
    if stages:
        print("Export CPU ms/frame by draws/frame  frames  total  pipeline  record  submit  fence"
              "  submits/frame  waits/frame")
    for band, group in sorted(stages.items()):
        n = group["swaps"]
        times = [group[k] / (1000 * n) for k in
                 ("total_us", "pipeline_us", "record_us", "submit_us", "fence_us")]
        print(f"{band}-{band + 249}", n, *(f"{ms:.3f}" for ms in times),
              f"{group['submits'] / n:.2f}", f"{group['waits'] / n:.2f}")

    cpu = cpu_usage(text)
    if cpu:
        print("CPU by draws/frame  frames  fps  process_ms/frame  command_ms/frame  process_cores")
    for band, (ms, n, process, command, _) in sorted(cpu.items()):
        print(f"{band}-{band + 249}", n, f"{1000 * n / ms:.2f}", f"{process / n:.2f}",
              f"{command / n:.2f}", f"{process / ms:.2f}")

    columns = ("pixel_draws", "plain_pct", "linear_pct", "no_mask_pct", "mixed_pct",
               "slots/mixed_draw", "fixed_pct", "single_mip_pct")
    previous = None
    for (width, band), counts in sorted(shader_usage(text).items()):
        if width != previous:
            print("Pixel draws by draws/frame ", "  ".join(columns[:width]))
            previous = width
        pixel = counts[0]
        values = [f"{100 * n / pixel:.2f}" for n in counts[1:]]
        if width >= 6:
            values[4] = f"{counts[5] / counts[4]:.2f}" if counts[4] else "n/a"
        print(f"{band}-{band + 249}", pixel, *values)

    usage = descriptor_usage(text)
    if usage:
        print("Descriptor sets by draws/frame  type  frames  fps  requests/frame  reuse_pct  writes/frame")
    for (band, kind), (n, ms, requests, reused, writes) in sorted(usage.items()):
        print(f"{band}-{band + 249}", kind, n, f"{1000 * n / ms:.2f}", f"{requests / n:.2f}",
              f"{100 * reused / requests:.2f}", f"{writes / n:.2f}")


PRESENT_ROW = re.compile(r"\s*-?\d+\s+(-?\d+)\s+(-?\d+)\s*")


def display_history(text, window=None):
    """Unique adjacent presents and frame-ready delays for a single layer."""
    # AOSP FrameTracker::dumpStats emits desired, actual and ready times (ns).
    # Each poll repeats a bounded history. Never time the gap between polls.
    intervals = set()
    delays = {}
    previous = origin = None
    for line in text.splitlines():
        row = PRESENT_ROW.fullmatch(line)
        if not row:
            previous = None
            continue
        actual, ready = map(int, row.groups())
        if not 0 < actual < 2**63 - 1:
            previous = None
            continue
        if origin is None:
            origin = actual
        if window and not window[0] <= actual - origin < window[1]:
            previous = None
            continue
        if previous is not None and actual > previous:
            intervals.add((previous, actual))
        if 0 < ready <= actual:
            delays[actual] = actual - ready
        previous = actual
    return sorted(intervals), sorted(delays.values()), origin


def display_samples(text, window=None):
    intervals, delays, _ = display_history(text, window)
    return sorted(b - a for a, b in intervals), delays


def present_intervals(text):
    return display_samples(text)[0]


def clock_events(trace, origin):
    """Align boot-time Perfetto events with the layer's monotonic clock."""
    offsets = []
    limits = []
    gpu = {}
    for packet in trace.packet:
        clocks = {c.clock_id: c.timestamp for c in packet.clock_snapshot.clocks}
        if 6 in clocks and 3 in clocks:  # BUILTIN_CLOCK_BOOTTIME, MONOTONIC
            offsets.append(clocks[6] - clocks[3])
        bundle = packet.ftrace_events
        if bundle.lost_events or bundle.error:
            raise ValueError("incomplete ftrace event stream")
        if bundle.ftrace_clock:
            raise ValueError("expected the default Android boot-time ftrace clock")
        for event in bundle.event:
            kind = event.WhichOneof("event")
            if kind == "cpu_frequency_limits":
                limit = event.cpu_frequency_limits
                limits.append((event.timestamp, limit.cpu_id, limit.max_freq))
            elif kind == "gpu_frequency":
                sample = event.gpu_frequency
                gpu.setdefault(sample.gpu_id, []).append((event.timestamp, sample.state))
    if not offsets or max(offsets) - min(offsets) > 2_000_000:
        raise ValueError("missing or inconsistent boot/monotonic offset (device suspended?)")
    base = origin + offsets[0]
    return (sorted((t - base, cpu, khz) for t, cpu, khz in limits),
            {i: sorted((t - base, khz) for t, khz in rows) for i, rows in gpu.items()})


def observed_frequency(rows, window):
    """Time-weighted clock between events only. No extrapolation across trace edges."""
    start, end = window
    total = weighted = peak = 0
    for (a, khz), (b, _) in zip(rows, rows[1:]):
        span = min(end, b) - max(start, a)
        if span > 0:
            total += span
            weighted += span * khz
            peak = max(peak, khz)
    if total:
        return total, weighted / total, peak


def report_clocks(trace, text, window):
    for line in text.splitlines():
        row = PRESENT_ROW.fullmatch(line)
        if row and 0 < int(row[1]) < 2**63 - 1:
            origin = int(row[1])
            break
    else:
        raise ValueError("no valid display timestamps for clock alignment")
    limits, gpu = clock_events(trace, origin)
    start, end = window
    # The first event for a CPU establishes a ceiling, not a measured drop.
    prior = {}
    for t, cpu, khz in limits:
        if t < start:
            prior[cpu] = khz
    for cpu, khz in sorted(prior.items()):
        print(f"before_window cpu={cpu} last_max_khz={khz}")
    for t, cpu, khz in limits:
        if t < start:
            continue
        if t >= end:
            break
        old = prior.get(cpu)
        if start <= t and old != khz:
            print(f"at_s={t/1e9:.3f} cpu={cpu} max_khz={khz}",
                  f"previous_khz={old if old is not None else 'unknown'}")
        prior[cpu] = khz
    for i, rows in sorted(gpu.items()):
        freq = observed_frequency(rows, window)
        if freq:
            span, mean, peak = freq
            print(f"gpu={i} sampled_s={span/1e9:.3f} mean_khz={mean:.0f} peak_khz={peak}")
        else:
            print(f"gpu={i} no bracketed clock samples in window")
    if not gpu:
        print("No GPU clock events in trace")
    if not prior:
        print("No CPU limit events before the end of the window")


def report_pacing(path, window=None):
    intervals, delays = display_samples(Path(path).read_text(errors="replace"), window)
    if not intervals:
        print(path, "No consecutive display timestamps")
        return
    n = len(intervals)
    # Nearest-rank percentiles. Use a little tolerance for nominal 33.33 ms frames.
    p95 = intervals[(95 * n - 1) // 100]
    p99 = intervals[(99 * n - 1) // 100]
    slow = sum(ns > 34_000_000 for ns in intervals)
    if window:
        # Count both short and long frames. A 16/50 ms pair also averages 30 FPS.
        short = sum(ns < 31_000_000 for ns in intervals)
        long = sum(ns > 36_000_000 for ns in intervals)
        regular = n - short - long
        print(path, f"window_s={window[0]/1e9:g}..{window[1]/1e9:g}",
              f"31-36ms={regular}/{n} ({100 * regular / n:.1f}%)",
              f"worst_ms={max(intervals)/1e6:.2f}", f"short={short} long={long}")
        if delays:
            print("ready_to_display_ms", f"frames={len(delays)}",
                  f"median={median(delays)/1e6:.2f}",
                  f"p95={delays[(95 * len(delays) - 1) // 100]/1e6:.2f}")
    print(path, "intervals  sampled_s  sampled_fps  median_ms  p95_ms  p99_ms  over_34ms")
    print(n, f"{sum(intervals) / 1e9:.2f}", f"{n * 1e9 / sum(intervals):.2f}",
          f"{median(intervals) / 1e6:.2f}", f"{p95 / 1e6:.2f}", f"{p99 / 1e6:.2f}",
          f"{slow}/{n}")


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description="Compare Vulkan or display timing samples.")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--compare-cpu", action="store_true",
                      help="Compare two driving logs with profileCpu enabled at similar draw counts")
    mode.add_argument("--pacing", action="store_true",
                      help="Read SurfaceFlinger --latency dumps for a single layer per file")
    parser.add_argument("--window", nargs=2, type=int, metavar=("START", "END"),
                        help="Measure pacing from START to END seconds after the first valid "
                             "present, excluding END. Also report 30 FPS cadence and ready delays.")
    parser.add_argument("--clocks", metavar="TRACE",
                        help="Perfetto trace from the same run with power/cpu_frequency_limits and "
                             "power/gpu_frequency. Requires perfetto Python bindings and --window.")
    parser.add_argument("paths", nargs="+")
    args = parser.parse_args()
    window = None
    if args.window:
        if not args.pacing or not 0 <= args.window[0] < args.window[1]:
            parser.error("--window needs --pacing and 0 <= START < END")
        window = tuple(sec * 1_000_000_000 for sec in args.window)
    if args.clocks:
        if not window or len(args.paths) != 1:
            parser.error("--clocks needs one --pacing log and --window START END")
        try:
            from perfetto.protos.perfetto.trace.perfetto_trace_pb2 import Trace
            from google.protobuf.message import DecodeError
        except ImportError as error:
            parser.error(f"--clocks needs the Python perfetto and protobuf packages ({error})")
        try:
            trace = Trace.FromString(Path(args.clocks).read_bytes())
            report_clocks(trace, Path(args.paths[0]).read_text(errors="replace"), window)
        except (OSError, ValueError, DecodeError) as error:
            parser.error(f"{args.clocks}: {error}")
    if args.compare_cpu:
        if len(args.paths) != 2:
            parser.error("--compare-cpu requires two logs")
        compare_cpu(args.paths)
    else:
        for path in args.paths:
            if args.pacing:
                report_pacing(path, window)
            else:
                report(path)
