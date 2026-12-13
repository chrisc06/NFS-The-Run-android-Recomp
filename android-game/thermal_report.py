"""Log live Android thermal reports separately from cached and overall status."""

import argparse
import json
import re
import subprocess
import time
from datetime import datetime, timezone

PACKAGE = "local.nfs.run"


def parse_thermal(text):
    overall = re.search(r"^\s*Thermal Status:\s*(\d+)", text, re.M)
    _, marker, live = text.partition("Current temperatures from HAL:")
    if not overall or not marker:
        raise ValueError("Missing overall status or live HAL section")
    live = live.split("Current cooling devices from HAL:", 1)[0]
    sensors = {}
    for value, name, status in re.findall(
        r"Temperature\{mValue=([^,]+),\s*mType=\d+,\s*mName=([^,]+),\s*mStatus=(\d+)\}", live
    ):
        if name in ("CPU", "GPU", "SOC", "SKIN", "BATTERY"):
            sensors[name] = {"reported": value, "status": int(status)}
    if not sensors:
        raise ValueError("No matching live sensor reports")
    return {"overall": int(overall[1]), "sensors": sensors}


def should_background(report):
    # The framework can still report LIGHT when a chip sensor reports CRITICAL.
    return report["overall"] >= 3 or any(s["status"] >= 3 for s in report["sensors"].values())


# Keep the requested policy names even when a vendor restricts access to stats.
READ_STATES = """
for policy in /sys/devices/system/cpu/cpufreq/policy[0-9]*; do
    [ -d "$policy" ] || continue
    echo "@${policy##*/}"
    cat "$policy/stats/time_in_state" 2>/dev/null || true
done
"""


def parse_states(text):
    policies = {}
    for block in text.split("@")[1:]:
        name, _, data = block.partition("\n")
        if not re.fullmatch(r"policy[0-9]+", name):
            continue
        states = {}
        for line in data.splitlines():
            fields = line.split()
            if len(fields) != 2 or not all(v.isdecimal() for v in fields):
                states.clear()
                break
            khz, ticks = map(int, fields)
            if not khz or khz in states:
                states.clear()
                break
            states[khz] = ticks
        policies[name] = states
    return policies


def policy_averages(previous, current):
    """Time-weighted kHz for each CPU policy, or None without a valid interval."""
    averages = dict.fromkeys(current)
    for name, states in current.items():
        before = previous.get(name, {})
        if not states or states.keys() != before.keys():
            continue
        delta = {khz: ticks - before[khz] for khz, ticks in states.items()}
        elapsed = sum(delta.values())
        if elapsed and min(delta.values()) >= 0:
            averages[name] = round(sum(k * v for k, v in delta.items()) / elapsed)
    return averages


def summarize(lines):
    """Count observed status codes. Never infer temperature or fill gaps between polls."""
    first = previous = None
    samples = gaps = 0
    worst_gap = 0.0
    totals = {}
    for number, line in enumerate(lines, 1):
        if not line.strip():
            continue
        try:
            row = json.loads(line)
            stamp = datetime.fromisoformat(row["utc"])
            if stamp.tzinfo is None or (previous and stamp <= previous):
                raise ValueError("expected increasing timestamps with time zones")
            sensors = row["sensors"]
            if not isinstance(sensors, dict):
                raise ValueError("expected sensor records")
            codes = {"overall": row["overall"]}
            for name in ("SOC", "CPU", "GPU", "SKIN", "BATTERY"):
                if name in sensors:
                    codes[name] = sensors[name]["status"]
            if any(type(code) is not int or not 0 <= code <= 6 for code in codes.values()):
                raise ValueError("invalid thermal status")
        except (ValueError, KeyError, TypeError) as error:
            raise ValueError(f"line {number}: {error}") from error
        first = first or stamp
        if previous:
            gap = (stamp - previous).total_seconds()
            worst_gap = max(worst_gap, gap)
            gaps += int(gap > 3)
        previous = stamp
        samples += 1
        for name, code in codes.items():
            entry = totals.setdefault(name, {"counts": [0] * 7, "first_nonzero_s": None})
            entry["counts"][code] += 1
            if code and entry["first_nonzero_s"] is None:
                entry["first_nonzero_s"] = (stamp - first).total_seconds()
    if not samples:
        raise ValueError("no thermal observations")
    return {"samples": samples, "span_s": (previous - first).total_seconds(),
            "gaps_over_3s": gaps, "largest_gap_s": worst_gap, "statuses": totals}


def print_summary(path):
    with open(path, encoding="utf-8-sig") as source:
        report = summarize(source)
    print(path, "samples", report["samples"], "span_s", report["span_s"],
          "gaps_over_3s", report["gaps_over_3s"], "largest_gap_s", report["largest_gap_s"])
    print("source  observed  missing  none  light  moderate  severe_or_higher  first_nonzero_s")
    for name, entry in report["statuses"].items():
        counts = entry["counts"]
        observed = sum(counts)
        first = entry["first_nonzero_s"]
        print(name, observed, report["samples"] - observed, *counts[:3], sum(counts[3:]),
              "n/a" if first is None else first)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--serial")
    mode.add_argument("--summary", nargs="+", metavar="JSONL",
                      help="Summarize saved one-second thermal logs without a connected device")
    parser.add_argument("--watch", action="store_true", help="Sample the current game process every second")
    parser.add_argument("--background-on-severe", action="store_true",
                        help="Return home if the foreground game reaches a severe thermal report")
    parser.add_argument("--cpu-frequencies", action="store_true",
                        help="Include system-wide average kHz by CPU policy over each interval")
    args = parser.parse_args()
    if args.summary:
        if args.watch or args.cpu_frequencies or args.background_on_severe:
            parser.error("--summary cannot be combined with live capture options")
        for path in args.summary:
            try:
                print_summary(path)
            except (OSError, ValueError) as error:
                parser.error(f"{path}: {error}")
        return
    if args.background_on_severe and not args.watch:
        parser.error("--background-on-severe requires --watch")

    from build_paths import sdk_home
    adb = sdk_home() / "platform-tools/adb.exe"

    def shell(command):
        return subprocess.check_output([adb, "-s", args.serial, "shell", command],
                                       text=True, timeout=8).strip()

    def game_pid():
        return shell(f"pidof {PACKAGE} || true")

    pid = game_pid() if args.watch else None
    if args.watch and not pid:
        raise SystemExit("Game is not running")
    previous = {}
    command = "dumpsys thermalservice"
    if args.cpu_frequencies:
        command += "\necho __CPU_STATES__\n" + READ_STATES
        if not args.watch:
            previous = parse_states(shell(READ_STATES))
            time.sleep(1)
    while True:
        thermal, _, states = shell(command).partition("__CPU_STATES__")
        report = parse_thermal(thermal)
        if args.cpu_frequencies:
            current = parse_states(states)
            report["cpu_policy_khz"] = policy_averages(previous, current)
            previous = current
        report["utc"] = datetime.now(timezone.utc).isoformat(timespec="milliseconds")
        print(json.dumps(report), flush=True)
        if not args.watch:
            return
        if args.background_on_severe and should_background(report):
            focus = shell("dumpsys window | grep mCurrentFocus || true")
            if f" {PACKAGE}/" in focus and game_pid() == pid:
                shell("input keyevent KEYCODE_HOME")
                raise SystemExit("Sent Home for the current game after a severe thermal report")
            return
        time.sleep(1)
        if game_pid() != pid:
            return


if __name__ == "__main__":
    main()
