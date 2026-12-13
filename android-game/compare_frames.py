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


def present_intervals(text):
    """Actual display intervals from one layer's SurfaceFlinger --latency dumps."""
    # AOSP FrameTracker::dumpStats emits desired, actual and ready times (ns).
    # Each poll repeats a bounded history. Never time the gap between polls.
    intervals = set()
    previous = None
    for line in text.splitlines():
        row = re.fullmatch(r"\s*-?\d+\s+(-?\d+)\s+-?\d+\s*", line)
        if not row:
            previous = None
            continue
        actual = int(row[1])
        if not 0 < actual < 2**63 - 1:
            previous = None
            continue
        if previous is not None and actual > previous:
            intervals.add((previous, actual))
        previous = actual
    return sorted(b - a for a, b in intervals)


def report_pacing(path):
    intervals = present_intervals(Path(path).read_text(errors="replace"))
    if not intervals:
        print(path, "No consecutive display timestamps")
        return
    n = len(intervals)
    # Nearest-rank percentiles. Use a little tolerance for nominal 33.33 ms frames.
    p95 = intervals[(95 * n - 1) // 100]
    p99 = intervals[(99 * n - 1) // 100]
    slow = sum(ns > 34_000_000 for ns in intervals)
    print(path, "intervals  sampled_s  sampled_fps  median_ms  p95_ms  p99_ms  over_34ms")
    print(n, f"{sum(intervals) / 1e9:.2f}", f"{n * 1e9 / sum(intervals):.2f}",
          f"{median(intervals) / 1e6:.2f}", f"{p95 / 1e6:.2f}", f"{p99 / 1e6:.2f}",
          f"{slow}/{n}")


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description="Compare Vulkan or display timing samples.")
    parser.add_argument("--pacing", action="store_true",
                        help="Read SurfaceFlinger --latency dumps for a single layer per file")
    parser.add_argument("paths", nargs="+")
    args = parser.parse_args()
    for path in args.paths:
        if args.pacing:
            report_pacing(path)
        else:
            report(path)
