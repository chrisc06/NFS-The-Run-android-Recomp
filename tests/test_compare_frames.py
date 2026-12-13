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
