from contextlib import redirect_stdout
import io
from pathlib import Path
import runpy
import tempfile
from types import SimpleNamespace as Record
import unittest

tool = runpy.run_path(str(Path(__file__).resolve().parents[1] / "android-game/compare_frames.py"))


def interval(ms=1000, n=30, batches=0, gpu_us=0):
    return (f"VK FRAME ms={ms} swaps={n} draws={n * 3100} exports=60\n"
            f"VK TIMING batches={batches} gpu_us={gpu_us} marker_wait_us=0\n")


class FrameReports(unittest.TestCase):
    def row(self, text):
        with tempfile.TemporaryDirectory() as tmp:
            trace = Path(tmp) / "trace.txt"
            trace.write_text(text)
            output = io.StringIO()
            with redirect_stdout(output):
                tool["report"](trace)
            return output.getvalue().splitlines()[-1].split()

    def test_normal_run_without_queries(self):
        row = self.row(interval() * 3 + interval(ms=3000))
        self.assertEqual(row, ["3000-3249", "4", "30.0", "n/a", "0.0", "20.0", "0"])

    def test_mixed_intervals(self):
        row = self.row(interval() * 3 + interval(batches=50, gpu_us=900000))
        self.assertEqual(row, ["3000-3249", "4", "30.0", "30.0", "0.0", "30.0", "1"])

    def test_export_timing_without_gpu_queries(self):
        stages = ("VK EXPORT_STAGES swaps=10 draws=31000 total_us=39000 pipeline_us=3000 "
                  "record_us=15000 submit_us=4000 fence_us=9000 submits=15 waits=0\n")
        text = (stages + stages.replace("swaps=10 draws=31000", "swaps=30 draws=92000")
                + stages.replace("swaps=10", "swaps=0") + stages.replace("31000", "240")
                + stages.split(" waits=")[0])
        self.assertEqual(self.row(text), ["3000-3249", "40", "1.950", "0.150", "0.750",
                                          "0.200", "0.450", "0.75", "0.00"])

    def test_shader_usage_counts_overlapping_variants_per_pixel_draw(self):
        first = "VK SHADERS swaps=1 draws=3110 pixel=100 plain=20 linear=80 no_mask=95\n"
        second = "VK SHADERS swaps=2 draws=6200 pixel=300 plain=180 linear=240 no_mask=205\r\n"
        text = (first + second + first.replace("swaps=1", "swaps=0")
                + first.replace("plain=20", "plain=101") + first.replace("draws=3110", "draws=410")
                + first.replace("pixel=100", "pixel=0") + first.rstrip())
        self.assertEqual(self.row(text), ["3000-3249", "400", "50.00", "80.00", "75.00"])

    def test_current_shader_counters_and_slot_weights(self):
        first = ("VK SHADERS swaps=1 draws=3110 pixel=100 plain=20 linear=80 no_mask=95 "
                 "mixed=10 slots=12 fixed=40 single_mip=100\n")
        second = ("VK SHADERS swaps=2 draws=6200 pixel=300 plain=180 linear=240 no_mask=205 "
                  "mixed=30 slots=68 fixed=80 single_mip=20\r\n")
        self.assertEqual(self.row(first + second),
                         ["3000-3249", "400", "50.00", "80.00", "75.00",
                          "10.00", "2.00", "30.00", "30.00"])

    def test_old_traces_do_not_dilute_new_hit_rates(self):
        common = "VK SHADERS swaps=1 draws=820 pixel=750 plain=200 linear=210 no_mask=11"
        mixed = common + " mixed=0 slots=0"
        fixed = mixed + " fixed=510"
        new = fixed + " single_mip=400"
        result = tool["shader_usage"]("\n".join([common, mixed, fixed, new, ""]))
        self.assertEqual([result[n, 750][0] for n in (4, 6, 7, 8)], [750] * 4)
        self.assertEqual(self.row(mixed + "\n")[-1], "n/a")

    def test_ignore_incomplete_or_impossible_shader_counters(self):
        common = "VK SHADERS swaps=1 draws=820 pixel=750 plain=200 linear=210 no_mask=11"
        for tail in (" mixed=1", " mixed=1 slots=0", " mixed=1 slots=13",
                     " mixed=40 slots=40 fixed=511", " mixed=0 slots=0 fixed=0 single_mip=751"):
            self.assertFalse(tool["shader_usage"](common + tail + "\n"))
        self.assertFalse(tool["shader_usage"](common.replace("pixel=750", "pixel=821") + "\n"))

    def test_descriptor_use_weighted_by_requests(self):
        pc = "VK FRAME ms=1000 swaps=10 draws=31000\n"
        first = "VK TEXTURES requests=20 reused=10 writes=10\n"
        second = "VK TEXTURES requests=180 reused=170 writes=10\n"
        text = pc + first + first + interval() + "unrelated log\n" + second
        self.assertEqual(self.row(text), ["3000-3249", "TEXTURES", "40", "20.00", "5.00",
                                          "90.00", "0.50"])

    def test_descriptor_reports_do_not_cross_frames(self):
        line = "VK CONSTANTS requests=32 reused=31 writes=1\n"
        text = (line + interval() + line + "VK FRAME bad\n" + line + interval(n=0) + line
                + "VK FRAME ms=1000 swaps=30 draws=99\n" + line + interval()
                + line.replace("writes=1", "writes=2") + line[:-1])
        self.assertEqual(tool["descriptor_usage"](text), {(3000, "CONSTANTS"): [30, 1000, 32, 31, 1]})

    def test_both_descriptor_types_in_one_frame(self):
        text = (interval() + "VK CONSTANTS requests=32 reused=31 writes=1\n"
                + "VK TEXTURES requests=20 reused=10 writes=10\n")
        self.assertEqual(tool["descriptor_usage"](text),
                         {(3000, "CONSTANTS"): [30, 1000, 32, 31, 1],
                          (3000, "TEXTURES"): [30, 1000, 20, 10, 10]})

    def test_cpu_uses_total_frames_and_includes_command_thread(self):
        slow = "VK CPU ms=1000 swaps=10 draws=31000 process_ms=3000 command_ms=200\n"
        fast = "VK CPU ms=1000 swaps=30 draws=92000 process_ms=2000 command_ms=300\n"
        text = slow + fast + slow.replace("swaps=10", "swaps=0") + fast.replace("ms=1000", "ms=0")
        self.assertEqual(self.row(text), ["3000-3249", "40", "20.00", "125.00", "12.50", "2.50"])

    def test_cpu_excludes_incomplete_reports_and_light_frames(self):
        row = "VK CPU ms=1000 swaps=30 draws=90000 process_ms=400 command_ms=90\n"
        text = row.replace("90000", "700") + row.replace("process_ms", "other") + row[:-2]
        self.assertEqual(tool["cpu_usage"](text), {})

    def test_cpu_match_weights_shared_frames_and_discards_unmatched_bands(self):
        low = "VK CPU ms=1000 swaps=20 draws=20000 process_ms=500 command_ms=200\n"
        high = "VK CPU ms=1000 swaps=10 draws=20000 process_ms=1000 command_ms=400\n"
        extra = low.replace("draws=20000", "draws=60000")
        a, b = tool["match_cpu"](2 * low + high + extra, low + 3 * high)
        self.assertEqual(a[:2], (30, 70))
        self.assertEqual(b[:2], (30, 50))
        self.assertEqual(a[2:], b[2:])
        self.assertEqual(a[2:], (40000 / 30, 15, 50, 20, 15))

    def test_cpu_match_handles_empty_or_disjoint_logs(self):
        line = "VK CPU ms=1000 swaps=20 draws=20000 process_ms=500 command_ms=200\n"
        self.assertEqual(tool["match_cpu"](line, ""), [])
        self.assertEqual(tool["match_cpu"](line, line.replace("20000", "25000")), [])

    def test_incomplete_or_empty_interval(self):
        self.assertEqual(tool["samples_by_draws"](interval(n=0) + interval(ms=0) + interval()[:-5]), {})


class DisplayIntervals(unittest.TestCase):
    @staticmethod
    def poll(*values):
        return "16666666\n" + "".join(f"1\t{v}\t2\n" for v in values)

    def test_only_unique_adjacent_frames(self):
        text = self.poll(1, 21, 41) + "@03:42:45\n" + self.poll(21, 41, 71)
        text += self.poll(901, 911)
        self.assertEqual(tool["present_intervals"](text), [10, 20, 20, 30])

    def test_invalid_fence_or_malformed_row_breaks_chain(self):
        text = self.poll(1, 0, 2, 2**63 - 1, 3, -1, 4)
        text += "bad line\n1 90 2\n1 90 2\n1 100 2\n"
        self.assertEqual(tool["present_intervals"](text), [10])

    def test_window_excludes_both_boundary_gaps_and_repeated_polls(self):
        text = self.poll(0, 100, 110, 125, 140) + self.poll(110, 125, 140, 180)
        intervals, delays = tool["display_samples"](text, (10, 40))
        self.assertEqual(intervals, [15])
        self.assertEqual(delays, [108, 123])

    def test_bad_ready_times_do_not_invalidate_actual_present(self):
        text = "0 10 0\n0 20 -1\n0 30 31\n0 40 9223372036854775807\n0 50 42\n"
        self.assertEqual(tool["display_samples"](text), ([10] * 4, [8]))

    def test_window_reports_short_and_long_frames(self):
        with tempfile.TemporaryDirectory() as tmp:
            trace = Path(tmp) / "latency.txt"
            trace.write_text("0 10000000 8000000\n0 26000000 23000000\n"
                             "0 76000000 72000000\n0 109000000 104000000\n")
            output = io.StringIO()
            with redirect_stdout(output):
                tool["report_pacing"](trace, (0, 1_000_000_000))
            self.assertIn("31-36ms=1/3 (33.3%) worst_ms=50.00 short=1 long=1", output.getvalue())
            self.assertIn("frames=4 median=3.50 p95=5.00", output.getvalue())

    def test_weighted_timing_and_slow_count(self):
        with tempfile.TemporaryDirectory() as tmp:
            trace = Path(tmp) / "latency.txt"
            stamps = [i * 33333333 + 1 for i in range(20)]
            trace.write_text(self.poll(*stamps, stamps[-1] + 50000000))
            output = io.StringIO()
            with redirect_stdout(output):
                tool["report_pacing"](trace)
            self.assertEqual(output.getvalue().splitlines()[-1].split(),
                             ["20", "0.68", "29.27", "33.33", "33.33", "50.00", "1/20"])


class ClockReports(unittest.TestCase):
    @staticmethod
    def packet(*events, offset=50, lost=False, clock=0):
        clocks = [Record(clock_id=6, timestamp=100 + offset), Record(clock_id=3, timestamp=100)]
        return Record(clock_snapshot=Record(clocks=clocks),
                      ftrace_events=Record(event=events, lost_events=lost, error=[], ftrace_clock=clock))

    @staticmethod
    def cpu(t, khz):
        return Record(WhichOneof=lambda _: "cpu_frequency_limits", timestamp=t,
                      cpu_frequency_limits=Record(cpu_id=4, max_freq=khz))

    @staticmethod
    def gpu(t, khz, index=0):
        return Record(WhichOneof=lambda _: "gpu_frequency", timestamp=t,
                      gpu_frequency=Record(gpu_id=index, state=khz))

    def test_weighted_gpu_clocks_exclude_unobserved_edges(self):
        rows = [(10, 100), (15, 400), (40, 250)]
        self.assertEqual(tool["observed_frequency"](rows, (0, 20)), (10, 250, 400))
        self.assertEqual(tool["observed_frequency"](rows, (13, 50)), (27, 10200 / 27, 400))
        self.assertIsNone(tool["observed_frequency"](rows, (40, 100)))
        self.assertIsNone(tool["observed_frequency"](rows[:1], (0, 100)))

    def test_align_and_sort_separate_devices_and_report_limits(self):
        trace = Record(packet=[
            self.packet(self.cpu(165, 800), self.cpu(170, 400), self.gpu(170, 100)),
            self.packet(self.cpu(151, 900), self.gpu(150, 300), self.gpu(151, 200, 1))])
        output = io.StringIO()
        with redirect_stdout(output):
            tool["report_clocks"](trace, "0 0 0\n0 100 90\n", (10, 20))
        lines = output.getvalue().splitlines()
        self.assertIn("before_window cpu=4 last_max_khz=900", lines)
        self.assertIn("max_khz=800 previous_khz=900", lines[1])
        self.assertIn("mean_khz=300 peak_khz=300", lines[2])
        self.assertEqual(lines[3], "gpu=1 no bracketed clock samples in window")

    def test_missing_data_is_not_evidence_of_stable_clocks(self):
        for packets in ([], [self.packet(), self.packet(offset=5_000_000)],
                        [self.packet(lost=True)], [self.packet(clock=2)]):
            with self.assertRaises(ValueError):
                tool["clock_events"](Record(packet=packets), 10)
        with self.assertRaisesRegex(ValueError, "no valid display"):
            tool["report_clocks"](Record(packet=[]), "0 9223372036854775807 1\n", (0, 20))
