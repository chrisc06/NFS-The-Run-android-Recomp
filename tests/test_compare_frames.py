from contextlib import redirect_stdout
import io
from pathlib import Path
import runpy
import tempfile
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
