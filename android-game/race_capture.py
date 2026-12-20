"""Sample the foreground game surface and Android thermals during a driving test.

Start when driving, then check the full trace and game clock for scene changes.
Records all thermal statuses without sending input or changing device settings.
"""
import argparse
from datetime import datetime, timezone
import json
from pathlib import Path
import shlex
import subprocess
import time

from build_paths import sdk_home
from compare_frames import PRESENT_ROW, display_history, display_samples
from thermal_report import PACKAGE, parse_thermal, summarize


def find_layer(text):
    candidates = []
    for line in text.splitlines():
        if f"SurfaceView[{PACKAGE}/" in line and "(BLAST)#" in line and "Background" not in line:
            candidates.append(line.strip().split("{", 1)[-1].split(" parent")[0].rstrip("}"))
    if len(candidates) != 1:
        raise ValueError(f"Expected one game surface, found {len(candidates)}")
    return candidates[0]


def trim_history(raw, first):
    """Keep only captured presents, never joining frames across dropped rows."""
    kept = []
    for line in raw.splitlines():
        row = PRESENT_ROW.fullmatch(line)
        if row and first <= int(row[1]) < 2**63 - 1:
            kept.append(line)
        elif kept and kept[-1]:
            kept.append("")
    return "\n".join(kept)


def latest(raw):
    return max((int(row[1]) for line in raw.splitlines()
                if (row := PRESENT_ROW.fullmatch(line)) and 0 < int(row[1]) < 2**63 - 1),
               default=0)


def continuity(pairs):
    """Measure uninterrupted display history and the slowest 60 adjacent intervals."""
    longest = missing = gaps = 0
    worst = None
    start = 0
    for i, (a, b) in enumerate(pairs):
        if i and a != pairs[i - 1][1]:
            if a < pairs[i - 1][1]:
                raise ValueError("Conflicting game surface histories")
            gaps += 1
            missing += a - pairs[i - 1][1]
            start = i
        longest = max(longest, b - pairs[start][0])
        if i - start >= 59:
            begin = pairs[i - 59][0]
            if worst is None or b - begin > worst[0]:
                worst = b - begin, begin
    return longest, gaps, missing, worst


def report(directory):
    with (directory / "hal.jsonl").open(encoding="utf-8") as samples:
        heat = summarize(samples)
    print(f"Thermal samples {heat['samples']} in {heat['span_s']:.2f} s, "
          f"gaps over 3 s {heat['gaps_over_3s']}")
    for sensor, data in heat["statuses"].items():
        print(f"{sensor} normal {data['counts'][0]}/{heat['samples']}, "
              f"first elevated {data['first_nonzero_s']} s")
    text = (directory / "pacing.txt").read_text(encoding="utf-8")
    pairs, _, origin = display_history(text)
    intervals = sorted(b - a for a, b in pairs)
    if not intervals:
        raise ValueError("No adjacent presents captured")
    longest, gaps, missing, worst = continuity(pairs)
    print(f"Longest continuous display history {longest / 1e9:.3f} s, "
          f"{gaps} gaps missing {missing / 1e6:.2f} ms")
    if worst:
        duration, begin = worst
        print(f"Slowest 60 consecutive intervals {60e9 / duration:.2f} FPS "
              f"at {(begin - origin) / 1e9:.3f} s")
    if longest < 600_000_000_000 or heat["span_s"] < 600:
        print("Insufficient continuous history for a ten-minute run.")
    sensors = ("overall", "SOC", "CPU", "GPU", "SKIN", "BATTERY")
    incomplete = [name for name in sensors if name not in heat["statuses"] or
                  sum(heat["statuses"][name]["counts"]) != heat["samples"]]
    if incomplete:
        print("Incomplete thermal readings for", ", ".join(incomplete))
    sampled = sum(intervals) / 1e9
    print(f"Displayed {len(intervals) / sampled:.2f} FPS across {sampled:.2f} s of adjacent "
          f"presents, p95 {intervals[(95 * len(intervals) - 1) // 100] / 1e6:.2f} ms, "
          f"worst {intervals[-1] / 1e6:.2f} ms")
    print("start_s covered_s fps over_25ms")
    minutes = {}
    minute_ns = 60_000_000_000
    for a, b in pairs:
        minute = (a - origin) // minute_ns
        if (b - origin) // minute_ns == minute:
            minutes.setdefault(minute, []).append(b - a)
    for start in range(0, int(heat["span_s"]) + 1, 60):
        timing = minutes.get(start // 60)
        if timing:
            print(start, round(sum(timing) / 1e9, 2), round(len(timing) * 1e9 / sum(timing), 2),
                  sum(ns > 25_000_000 for ns in timing))
        else:
            print(start, 0, "n/a", "n/a")
    print("Check driving footage and the game clock separately. Display timestamps alone "
          "cannot confirm game speed or distinct simulation frames.")


def focused(text):
    for line in text.splitlines():
        key, _, window = line.partition("=")
        if key.strip() == "mCurrentFocus" and f" {PACKAGE}/" in window:
            return True
    return False


def capture(shell, directory, seconds):
    pid = shell(f"pidof {PACKAGE} || true").strip()
    if not pid.isdecimal() or not focused(shell("dumpsys window | grep mCurrentFocus || true")):
        raise ValueError("The game needs to be in the foreground")
    layer = find_layer(shell("dumpsys SurfaceFlinger --list"))
    latency = "dumpsys SurfaceFlinger --latency " + shlex.quote(layer)
    first = latest(shell(latency))
    if not first:
        raise ValueError("Game surface has no display history")
    directory.mkdir(parents=True, exist_ok=False)
    start = time.monotonic()
    newest, last_advance = first, start
    with (directory / "hal.jsonl").open("x", encoding="utf-8") as hal, (
        directory / "pacing.txt"
    ).open("x", encoding="utf-8") as pacing:
        while True:
            tick = time.monotonic()
            raw = shell(f"pidof {PACKAGE} || true; dumpsys window | grep mCurrentFocus; "
                        f"echo __HAL__; dumpsys thermalservice; echo __LAYER__; {latency}")
            identity, _, rest = raw.partition("__HAL__")
            if identity.splitlines()[:1] != [pid] or not focused(identity):
                raise ValueError("Game process or foreground changed")
            thermal, sep, rows = rest.partition("__LAYER__")
            data = parse_thermal(thermal)
            data["utc"] = datetime.now(timezone.utc).isoformat(timespec="milliseconds")
            print(json.dumps(data), file=hal, flush=True)
            print("@" + data["utc"], trim_history(rows, first), sep="\n", file=pacing, flush=True)
            current = latest(rows)
            if not sep or not current:
                raise ValueError("Lost game surface")
            if current > newest:
                newest, last_advance = current, tick
            elif tick - last_advance > 3:
                raise ValueError("Game surface has no new presents for over 3 s")
            if tick - start >= seconds:
                break
            time.sleep(max(0, .9 - (time.monotonic() - tick)))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--serial", help="ADB serial. Omit to read a previous capture.")
    parser.add_argument("--seconds", type=int, default=605)
    args = parser.parse_args()
    if args.seconds <= 0:
        parser.error("--seconds must be positive")
    try:
        if args.serial:
            adb = sdk_home() / "platform-tools/adb.exe"

            def shell(command):
                return subprocess.check_output([adb, "-s", args.serial, "shell", command],
                                               timeout=8).decode(errors="replace").replace("\r", "")

            capture(shell, args.directory, args.seconds)
        report(args.directory)
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
