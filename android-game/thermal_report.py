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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--serial", required=True)
    parser.add_argument("--watch", action="store_true", help="Sample the current game process every second")
    parser.add_argument("--background-on-severe", action="store_true",
                        help="Return home if the foreground game reaches a severe thermal report")
    args = parser.parse_args()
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
    while True:
        report = parse_thermal(shell("dumpsys thermalservice"))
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
