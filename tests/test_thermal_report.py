from pathlib import Path
import runpy
import unittest

tool = runpy.run_path(str(Path(__file__).resolve().parents[1] / "android-game/thermal_report.py"))
parse = tool["parse_thermal"]
should_background = tool["should_background"]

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
        self.assertFalse(should_background(report))

    def test_critical_chip_with_light_overall(self):
        report = parse(DUMP.replace("mName=GPU, mStatus=0", "mName=GPU, mStatus=4"))
        self.assertEqual(report["overall"], 1)
        self.assertTrue(should_background(report))
        self.assertTrue(should_background(parse(DUMP.replace("Status: 1", "Status: 3"))))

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
