import json
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
import runpy
import sys
from types import SimpleNamespace
import unittest
from unittest.mock import patch

tool = runpy.run_path(str(Path(__file__).resolve().parents[1] / "android-game/thermal_report.py"))
parse = tool["parse_thermal"]

DUMP = """Thermal Status: 1
Cached temperatures:
    Temperature{mValue=95.289, mType=0, mName=CPU, mStatus=4}
Current temperatures from HAL:
    Temperature{mValue=58.228, mType=0, mName=CPU, mStatus=0}
    Temperature{mValue=58.228, mType=1, mName=GPU, mStatus=0}
    Temperature{mValue=39.523, mType=3, mName=SKIN, mStatus=1}
    Temperature{mValue=35.3, mType=2, mName=BATTERY, mStatus=0}
Current cooling devices from HAL:
    TemperatureThreshold{mType=0, mName=CPU, mHotThrottlingThresholds=[NaN, NaN]}
"""


class ThermalReports(unittest.TestCase):
    def test_only_live_readings(self):
        report = parse(DUMP)
        self.assertEqual(report["sensors"]["CPU"], {"reported": "58.228", "status": 0})
        self.assertEqual(report["sensors"]["SKIN"]["reported"], "39.523")
        self.assertEqual(report["sensors"]["BATTERY"]["reported"], "35.3")

    def test_watch_reports_high_status_without_interrupting_game(self):
        critical_gpu = DUMP.replace("mName=GPU, mStatus=0", "mName=GPU, mStatus=4")
        severe_overall = DUMP.replace("Status: 1", "Status: 3")
        output = StringIO()
        with patch.object(sys, "argv", ["thermal_report.py", "--serial", "test", "--watch"]), \
                patch.dict(sys.modules, build_paths=SimpleNamespace(sdk_home=lambda: Path("sdk"))), \
                patch("time.sleep"), redirect_stdout(output), \
                patch("subprocess.check_output", side_effect=["123", critical_gpu, "123",
                                                             severe_overall, ""]) as shell:
            tool["main"]()
        first, second = map(json.loads, output.getvalue().splitlines())
        self.assertEqual((first["overall"], first["sensors"]["GPU"]["status"]), (1, 4))
        self.assertEqual(second["overall"], 3)
        pid_command = "pidof local.nfs.run || true"
        self.assertEqual([call.args[0][-1] for call in shell.call_args_list],
                         [pid_command, "dumpsys thermalservice", pid_command,
                          "dumpsys thermalservice", pid_command])

    def test_cached_only_is_unavailable(self):
        with self.assertRaises(ValueError):
            parse(DUMP.split("Current temperatures")[0])


class CpuFrequencies(unittest.TestCase):
    def test_per_policy_deltas(self):
        before = tool["parse_states"]("@policy0\n1000 500\n2000 0\n@policy4\n3000 100")
        after = tool["parse_states"]("@policy4\n3000 102\n@policy0\n2000 3\n1000 501")
        self.assertEqual(tool["policy_averages"](before, after), {"policy0": 1750, "policy4": 3000})

    def test_missing_and_invalid_intervals(self):
        parse_states = tool["parse_states"]
        self.assertEqual(parse_states(""), {})
        before = parse_states("@policy0\n1000 10\n2000 20")
        for data in ("", "1000 11", "1000 10\n2000 20", "1000 9\n2000 34",
                     "1000 11\n2000 21\ninvalid", "1000 11\n2000 21\n1000 11"):
            with self.subTest(data=data):
                current = parse_states("@policy0\n" + data)
                self.assertEqual(tool["policy_averages"](before, current), {"policy0": None})
        self.assertEqual(tool["policy_averages"]({}, before), {"policy0": None})


class ThermalSummary(unittest.TestCase):
    def row(self, second, overall=0, soc=None):
        sensors = {} if soc is None else {"SOC": {"reported": "95.289", "status": soc}}
        return json.dumps({"utc": f"2026-01-01T04:05:{second:02d}+00:00",
                           "overall": overall, "sensors": sensors})

    def test_sensor_and_framework_are_counted_separately(self):
        rows = [self.row(0, 0, 0), self.row(1, 0, 3), self.row(8, 2), self.row(9, 0, 4)]
        result = tool["summarize"](rows)
        self.assertEqual(result["samples"], 4)
        self.assertEqual(result["span_s"], 9)
        self.assertEqual(result["largest_gap_s"], 7)
        self.assertEqual(result["gaps_over_3s"], 1)
        self.assertEqual(result["statuses"]["SOC"]["counts"], [1, 0, 0, 1, 1, 0, 0])
        self.assertEqual(result["statuses"]["SOC"]["first_nonzero_s"], 1)
        self.assertEqual(result["statuses"]["overall"]["first_nonzero_s"], 8)

    def test_never_infer_severity_from_vendor_values(self):
        result = tool["summarize"]([self.row(0, 0, 0)])
        self.assertIsNone(result["statuses"]["SOC"]["first_nonzero_s"])
        self.assertNotIn("GPU", result["statuses"])

    def test_invalid_or_combined_recordings(self):
        for rows in ([], ["{"], [self.row(0, 7)], [self.row(1), self.row(0)],
                     [self.row(1), self.row(1)], [self.row(1, 0, True)]):
            with self.subTest(rows=rows), self.assertRaises(ValueError):
                tool["summarize"](rows)
