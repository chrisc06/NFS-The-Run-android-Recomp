from pathlib import Path
import re
from statistics import median
import sys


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


if __name__ == "__main__":
    for arg in sys.argv[1:]:
        report(arg)
