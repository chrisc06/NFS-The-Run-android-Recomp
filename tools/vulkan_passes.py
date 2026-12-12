"""Summarize sampled Vulkan batches from trace.txt (--ez profilePasses true).

Pass timestamps cover a whole pass, including any non-stencil work. They
exclude work outside passes and do not by themselves measure frame time.
"""
import argparse
from collections import Counter
from pathlib import Path
import re
from statistics import median

HEADER = re.compile(r"VK PASSES count=(\d+)(?: limit=(\d+))?$")
PASS = re.compile(
    r"VK PASS (\d+) (\d+)x(\d+) c(\d+) d(\d+) draws=(\d+) us=(\d+)"
    r"(?: stencil_color=(\d+) stencil_depth=(\d+))?$"
)


def summarize(lines, min_draws=0, legacy_limit=256):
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

    for line in lines:
        line = line.rstrip()
        header = HEADER.search(line)
        if header:
            finish()
            count = int(header[1])
            limit = int(header[2]) if header[2] else legacy_limit
            batch = Counter()
            index = 0
            invalid = not count
            continue
        if batch is None:
            continue
        row = PASS.search(line)
        if not row:
            if "VK PASS " in line:
                invalid = True
            continue
        number, _, _, colors, depth, draws, us, color_bits, depth_bits = map(
            int, row.groups("0")
        )
        invalid |= number != index or color_bits + depth_bits > draws
        index += 1
        batch["passes"] += 1
        batch["draws"] += draws
        batch["pass_us"] += us
        if not colors and depth:
            batch["depth_only_us"] += us
        if colors >= 2:
            batch["multiple_color_us"] += us
        if row[8] is None:
            batch["untagged"] += 1
        else:
            batch["stencil_from_color"] += color_bits
            batch["stencil_from_depth"] += depth_bits
            if color_bits or depth_bits:
                batch["with_stencil_us"] += us
    finish()
    return batches, skipped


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
        with path.open(encoding="utf-8", errors="replace") as data:
            batches, skipped = summarize(data, args.min_draws, args.legacy_limit)
        print(path.name, len(batches), "sampled batches, skipped", dict(skipped))
        if not batches:
            continue
        print("  Medians per sampled batch")
        keys = ["passes", "draws", "pass_us", "depth_only_us", "multiple_color_us"]
        if any(b["untagged"] for b in batches):
            print("  Legacy data has no stencil tags.")
        else:
            keys += ["stencil_from_color", "stencil_from_depth", "with_stencil_us"]
        for key in keys:
            value = median(b[key] for b in batches)
            if key.endswith("_us"):
                print(f"  {key[:-3]:24s} {value / 1000:8.2f} ms")
            else:
                print(f"  {key:24s} {value:8.1f}")


if __name__ == "__main__":
    main()
