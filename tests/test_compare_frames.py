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
            return output.getvalue().splitlines()[1].split()

    def test_normal_run_without_queries(self):
        row = self.row(interval() * 3 + interval(ms=3000))
        self.assertEqual(row, ["3000-3249", "4", "30.0", "n/a", "0.0", "20.0", "0"])

    def test_mixed_intervals(self):
        row = self.row(interval() * 3 + interval(batches=50, gpu_us=900000))
        self.assertEqual(row, ["3000-3249", "4", "30.0", "30.0", "0.0", "30.0", "1"])

    def test_incomplete_or_empty_interval(self):
        self.assertEqual(tool["samples_by_draws"](interval(n=0) + interval(ms=0) + interval()[:-5]), {})
