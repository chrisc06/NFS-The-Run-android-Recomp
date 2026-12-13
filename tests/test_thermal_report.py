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
