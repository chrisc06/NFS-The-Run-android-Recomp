"""Summarize sampled Vulkan batches from trace.txt (--ez profilePasses true).

Pass timestamps cover a whole pass, including any non-stencil work. Gap
counters describe work before each pass, including the first. Neither the
timings nor the counters measure frame time or isolate the cost of a copy.
Add --ez probeHalfRes true on the device to group timed 512x280 two-draw
passes by the ordered pair of guest pixel shaders that actually ran.
"""
import argparse
from collections import Counter
from pathlib import Path
import re
from statistics import median

HEADER = re.compile(r"VK PASSES count=(\d+)(?: limit=(\d+))?(?: tail_us=(\d+))?$")
HALF_RES = re.compile(
    r"VK HALF_RES_DRAW pass=(\d+) ps0=([0-9A-F]{16}) ps1=([0-9A-F]{16}) us=(\d+)$"
)
PASS = re.compile(
    r"VK PASS (?P<number>\d+) (?P<width>\d+)x(?P<height>\d+) c(?P<colors>\d+) d(?P<depth>\d+)"
    r" draws=(?P<draws>\d+) us=(?P<us>\d+)(?: gap_us=(?P<gap_us>\d+))?"
    r"(?: stencil_color=(?P<color_bits>\d+) stencil_depth=(?P<depth_bits>\d+))?"
    r"(?: bar=(?P<barriers>\d+) cb=(?P<buffer_regions>\d+)/(?P<buffer_bytes>\d+)B"
    r" c2i=(?P<image_regions>\d+)/px(?P<max_image_pixels>\d+)"
    r" disp=(?P<dispatches>\d+)/g(?P<max_dispatch_groups>\d+)"
    r" geom=(?P<geometry_regions>\d+)/(?P<geometry_bytes>\d+)B)?$"
)
GAP_TOTALS = ("barriers", "buffer_regions", "buffer_bytes", "image_regions",
              "dispatches", "geometry_regions", "geometry_bytes")
GAP_PEAKS = ("max_image_pixels", "max_dispatch_groups")


def summarize(lines, min_draws=0, legacy_limit=256, shader_times=None):
    batches = []
    skipped = Counter()
    batch = None

    def finish():
        if batch is None:
            return
        if index != count or invalid:
            skipped["incomplete"] += 1
        elif limit and count >= limit:
            skipped["at limit"] += 1
        elif batch["draws"] < min_draws:
            skipped["below draw filter"] += 1
        else:
            batches.append(batch)
            if shader_times is not None:
                for pair, elapsed in samples:
                    shader_times.setdefault(pair, []).append(elapsed)

    for line in lines:
        line = line.rstrip()
        header = HEADER.search(line)
        if header:
            finish()
            count = int(header[1])
            limit = int(header[2]) if header[2] else legacy_limit
            batch = Counter()
            pending = None
            samples = []
            if header[3] is not None:
                batch["tail_us"] = int(header[3])
            index = 0
            invalid = not count
            continue
        if batch is None:
            continue
        if shader_times is not None and "VK HALF_RES_DRAW " in line:
            pending = HALF_RES.search(line)
            continue
        row = PASS.search(line)
        if not row:
            if "VK PASS " in line:
                invalid = True
            continue
        fields = {k: int(v) for k, v in row.groupdict().items() if v is not None}
        draws, us = fields["draws"], fields["us"]
        # Match only the next pass in this batch. A dropped log row must not
        # attribute another pass's timing to the previous pair of shaders.
        if (pending and int(pending[1]) == index and int(pending[4]) == us and
                (fields["width"], fields["height"], fields["colors"], fields["depth"], draws)
                == (512, 280, 1, 1, 2)):
            samples.append(((pending[2], pending[3]), us))
        pending = None
        color_bits, depth_bits = fields.get("color_bits", 0), fields.get("depth_bits", 0)
        invalid |= fields["number"] != index or color_bits + depth_bits > draws
        # A partial extended row must not become a legacy row with zero copies.
        has_gap = "gap_us" in fields
        if (has_gap != ("barriers" in fields)
                or (has_gap and "color_bits" not in fields)
                or ("tail_us" in batch and not has_gap)
                or (index and has_gap != ("first_gap_us" in batch))):
            invalid = True
            continue
        if has_gap:
            batch["inter_pass_us" if index else "first_gap_us"] += fields["gap_us"]
            for key in GAP_TOTALS:
                batch[key] += fields[key]
            for key in GAP_PEAKS:
                batch[key] = max(batch[key], fields[key])
        index += 1
        batch["passes"] += 1
        batch["draws"] += draws
        batch["pass_us"] += us
        if not fields["colors"] and fields["depth"]:
            batch["depth_only_us"] += us
        if fields["colors"] >= 2:
            batch["multiple_color_us"] += us
        if "color_bits" not in fields:
            batch["untagged"] += 1
        else:
            batch["stencil_from_color"] += color_bits
            batch["stencil_from_depth"] += depth_bits
            if color_bits or depth_bits:
                batch["with_stencil_us"] += us
    finish()
    return batches, skipped


def print_medians(batches, keys):
    for key in keys:
        value = median(b[key] for b in batches)
        if key.endswith("_us"):
            print(f"  {key[:-3]:24s} {value / 1000:8.2f} ms")
        else:
            print(f"  {key:24s} {value:8.1f}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", nargs="+", type=Path)
    parser.add_argument("--min-draws", type=int, default=0)
    parser.add_argument("--legacy-limit", type=int, default=256,
                        help="Query cap of builds that omit limit= in the log (default 256)")
    args = parser.parse_args()
    if args.legacy_limit < 1:
        parser.error("--legacy-limit must be positive")
    for path in args.logs:
        shader_times = {}
        with path.open(encoding="utf-8", errors="replace") as data:
            batches, skipped = summarize(data, args.min_draws, args.legacy_limit, shader_times)
        print(path.name, len(batches), "sampled batches, skipped", dict(skipped))
        if not batches:
            continue
        for pair, times in sorted(shader_times.items(), key=lambda p: -sum(p[1])):
            print(f"  512x280 ps0={pair[0]} ps1={pair[1]} n={len(times)} "
                  f"median={median(times) / 1000:.3f} ms per pass")
        print("  Medians per sampled batch")
        keys = ["passes", "draws", "pass_us", "depth_only_us", "multiple_color_us"]
        if any(b["untagged"] for b in batches):
            print("  Legacy data has no stencil tags.")
        else:
            keys += ["stencil_from_color", "stencil_from_depth", "with_stencil_us"]
        print_medians(batches, keys)
        measured = [b for b in batches if "first_gap_us" in b]
        if measured:
            print(f"  Gap medians for {len(measured)} batches with pre-pass counters")
            print_medians(measured, ("first_gap_us", "inter_pass_us"))
            print_medians(measured, GAP_TOTALS + GAP_PEAKS)
        tails = [b for b in batches if "tail_us" in b]
        if tails:
            print(f"  Tail median for {len(tails)} batches with end timestamps")
            print_medians(tails, ("tail_us",))


if __name__ == "__main__":
    main()
