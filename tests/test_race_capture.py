from contextlib import redirect_stdout
from datetime import datetime
from io import StringIO
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch

with patch.object(sys, "path", [str(Path(__file__).resolve().parents[1] / "android-game"), *sys.path]):
    import race_capture as race


LAYER = "13f1599 SurfaceView[local.nfs.run/local.nfs.run.RunActivity](BLAST)#71544"
LIST = "RequestedLayerState{" + LAYER + " parentId=71543}\r\n"
FOCUS = "  mCurrentFocus=Window{123 u0 local.nfs.run/local.nfs.run.RunActivity}\r\n"
PENDING = 2**63 - 1
SECOND = 10**9


def poll(*values):
    return "16666666\r\n" + "".join(f"1\t{v}\t2\r\n" for v in values)


def sample(rows, pid="42", focus=FOCUS, overall=0, soc=0):
    return (f"{pid}\r\n{focus}__HAL__\r\nThermal Status: {overall}\r\n"
            "Current temperatures from HAL:\r\n"
            f"Temperature{{mValue=88, mType=0, mName=SOC, mStatus={soc}}}\r\n"
            "Temperature{mValue=39, mType=3, mName=SKIN, mStatus=0}\r\n"
            f"__LAYER__\r\n{rows}")


class Clock:
    elapsed = 0

    def monotonic(self):
        return self.elapsed

    def sleep(self, seconds):
        self.elapsed += seconds

    def now(self, tz):
        return datetime.fromtimestamp(self.elapsed, tz)


class RaceCapture(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.directory = Path(tmp.name) / "drive"

    def capture(self, *samples, seconds=1):
        shell = Mock(side_effect=["42\r\n", FOCUS, LIST, poll(10, 20, PENDING), *samples])
        clock = Clock()
        with patch.object(race, "time", clock), patch.object(race, "datetime", clock):
            race.capture(shell, self.directory, seconds)
        return [call.args[0] for call in shell.call_args_list]

    def test_exact_layer_name_including_id(self):
        others = LIST.replace("SurfaceView", "Background for SurfaceView")
        others += LIST.replace("local.nfs.run/", "local.nfs.run.beta/")
        self.assertEqual(race.find_layer(others + LIST), LAYER)
        self.assertEqual(race.find_layer(LAYER), LAYER)
        for data in (others, LIST + LIST.replace("#71544", "#71545")):
            with self.assertRaisesRegex(ValueError, "Expected one game surface"):
                race.find_layer(data)

    def test_severe_sensor_and_overall_are_recorded_without_input_or_stopping(self):
        commands = self.capture(sample(poll(10, 20, 30), soc=4),
                                sample(poll(20, 30, 40), overall=3),
                                sample(poll(30, 40, 50)))
        self.assertEqual(commands[3], f"dumpsys SurfaceFlinger --latency '{LAYER}'")
        self.assertFalse(any("input" in command or "HOME" in command for command in commands))
        logs = (self.directory / "hal.jsonl").read_text().splitlines()
        rows = [json.loads(line) for line in logs]
        self.assertEqual([row["overall"] for row in rows], [0, 3, 0])
        self.assertEqual([row["sensors"]["SOC"]["status"] for row in rows], [4, 0, 0])
        self.assertTrue(all(row["sensors"]["SKIN"]["status"] == 0 for row in rows))
        text = (self.directory / "pacing.txt").read_text()
        self.assertEqual(race.display_samples(text)[0], [10, 10, 10])

    def test_requires_single_process_and_foreground(self):
        for pid, focus in (("", FOCUS), ("42 43", FOCUS), ("42", "mCurrentFocus=null")):
            with self.subTest(pid=pid, focus=focus), self.assertRaisesRegex(ValueError, "foreground"):
                race.capture(Mock(side_effect=[pid, focus]), self.directory, 1)
        self.assertFalse(self.directory.exists())

    def test_rejects_changed_identity_before_recording(self):
        for index, bad in enumerate((sample(poll(30), pid="84"),
                                     sample(poll(30), focus=FOCUS.replace("run/", "run.beta/")))):
            self.directory = self.directory.with_name(str(index))
            with self.assertRaisesRegex(ValueError, "process or foreground changed"):
                self.capture(bad)
            self.assertEqual((self.directory / "hal.jsonl").read_text(), "")

    def test_only_valid_new_presents_count(self):
        self.assertEqual(race.latest(poll(-1, PENDING, 0)), 0)
        self.assertEqual(race.latest(poll(101, 100, PENDING)), 101)
        for bad in ("not a row", "1 5 2", f"1 {PENDING} 2", "1 0 2", "1 -1 2"):
            text = poll(5, 10, 20) + bad + "\r\n1 40 2\r\n1 70 2\r\n"
            with self.subTest(bad=bad):
                self.assertEqual(race.display_samples(race.trim_history(text, 10))[0], [10, 30])

    def test_stale_surface_stops_after_grace_period(self):
        with self.assertRaisesRegex(ValueError, "no new presents"):
            self.capture(*[sample(poll(10, 20, PENDING))] * 5, seconds=60)

    def test_lost_surface(self):
        with self.assertRaisesRegex(ValueError, "Lost game surface"):
            self.capture(sample(poll(0, PENDING)))

    def test_repeated_history_without_adjacent_presents(self):
        stale = sample(poll(10, 20, PENDING))
        self.capture(stale, stale, sample(poll(50)))
        output = StringIO()
        with redirect_stdout(output), self.assertRaisesRegex(ValueError, "No adjacent presents"):
            race.report(self.directory)
        self.assertIn("overall normal 3/3", output.getvalue())

    def test_long_interval_inside_one_poll_counts_once(self):
        slow = sample(poll(20, 20 + 4 * SECOND))
        self.capture(slow, slow, slow)
        output = StringIO()
        with redirect_stdout(output):
            race.report(self.directory)
        self.assertIn("Displayed 0.25 FPS across 4.00 s", output.getvalue())
        self.assertIn("worst 4000.00 ms", output.getvalue())

    def test_rolling_rate_does_not_span_disconnected_polls(self):
        part = [(i, i + 1) for i in range(59)]
        other = [(i, i + 1) for i in range(1000, 1059)]
        self.assertEqual(race.continuity(part + other), (59, 1, 941, None))
        self.assertEqual(race.continuity(part + other + [(1059, 1070)]),
                         (70, 1, 941, (70, 1000)))
        with self.assertRaisesRegex(ValueError, "Conflicting"):
            race.continuity([(1, 3), (2, 4)])

    def test_ten_minutes_split_by_one_missing_present(self):
        times = [i * SECOND // 60 for i in range(36002)]
        pairs = list(zip(times, times[1:]))
        self.assertEqual(race.continuity(pairs)[3], (SECOND, 0))
        del pairs[18000]
        longest, gaps, missing, worst = race.continuity(pairs)
        self.assertEqual(sum(b - a for a, b in pairs), 600 * SECOND)
        self.assertEqual(longest, 300 * SECOND)
        self.assertEqual((gaps, missing, worst), (1, SECOND // 60, (SECOND, 0)))

    def test_windows_exclude_poll_gaps_and_show_missing_coverage(self):
        self.directory.mkdir()
        heat = (json.dumps({"utc": f"2026-01-01T00:0{minute}:01+00:00",
                            "overall": 0, "sensors": {}}) for minute in [0, 2])
        (self.directory / "hal.jsonl").write_text("\n".join(heat))
        first = [SECOND + i * 20_000_000 for i in range(19)]
        text = poll(*first) + poll(first[-1], first[-1] + 30_000_000)
        text += poll(SECOND * 121, SECOND * 121 + 40_000_000)
        (self.directory / "pacing.txt").write_bytes(text.encode())
        output = StringIO()
        with redirect_stdout(output):
            race.report(self.directory)
        report = output.getvalue()
        self.assertIn("gaps over 3 s 1", report)
        self.assertIn("Incomplete thermal readings for SOC, CPU, GPU, SKIN, BATTERY", report)
        self.assertIn("Longest continuous display history 0.390 s, 1 gaps", report)
        self.assertIn("Insufficient continuous history", report)
        self.assertIn("Displayed 46.51 FPS across 0.43 s", report)
        self.assertIn("p95 30.00 ms, worst 40.00 ms", report)
        self.assertIn("0 0.39 48.72 1\n60 0 n/a n/a\n120 0.04 25.0 1", report)
