from pathlib import Path
import re
from statistics import median
import sys

# Compare similar draw counts only. Counts cannot identify scenes by themselves.
def report(path):
    samples = {}
    for frame, timing in re.findall(r"VK FRAME ([^\n]+)\nVK TIMING ([^\n]+)\n", Path(path).read_text(errors="replace")):
        v = {k:int(val) for k,val in re.findall(r"(\w+)=(\d+)", frame+" "+timing)}
        n = v["swaps"]
        if not n or not v["ms"] or not v["batches"]:
            continue
        band = int(v["draws"] / n // 250)*250
        if band < 500:
            continue
        samples.setdefault(band, []).append((n*1000/v["ms"], v["gpu_us"]/1000/n, v.get("tile_clears",0)/n))
    print(path, "draws/frame  samples  median_fps  batch_ms/frame  clears/frame")
    for band, rows in sorted(samples.items()):
        if len(rows)>=4:
            print(f"{band}-{band+249}",len(rows),*(round(median(c),2) for c in zip(*rows)))
for arg in sys.argv[1:]:
    report(arg)
