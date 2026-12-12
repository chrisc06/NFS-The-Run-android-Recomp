import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from vulkan_passes import summarize


class PassTests(unittest.TestCase):
    def test_only_tagged_draws_count_as_stencil(self):
        rows, skipped = summarize([
            "VK PASSES count=3 limit=1024",
            "VK PASS 0 960x528 c0 d1 draws=9 us=133 stencil_color=0 stencil_depth=0",
            "AUDIO frames=190 underruns=0",
            "VK PASS 1 480x264 c0 d1 draws=18 us=201 stencil_color=8 stencil_depth=8",
            "VK PASS 2 960x528 c4 d1 draws=5 us=41 stencil_color=0 stencil_depth=0",
        ])
        self.assertFalse(skipped)
        self.assertEqual(len(rows), 1)
        self.assertEqual(rows[0]["draws"], 32)
        self.assertEqual(rows[0]["depth_only_us"], 334)
        self.assertEqual(rows[0]["multiple_color_us"], 41)
        self.assertEqual(rows[0]["with_stencil_us"], 201)
        self.assertEqual(rows[0]["stencil_from_color"], 8)
        self.assertEqual(rows[0]["stencil_from_depth"], 8)

    def test_legacy_data_is_not_treated_as_zero_stencil_work(self):
        rows, _ = summarize(["VK PASSES count=1", "VK PASS 0 1x1 c0 d1 draws=9 us=20"])
        self.assertEqual(rows[0]["untagged"], 1)

    def test_legacy_limit_does_not_override_explicit_limit(self):
        row = "VK PASS 0 1x1 c0 d1 draws=8 us=10"
        rows, skipped = summarize([
            "VK PASSES count=1", row, "VK PASSES count=1 limit=2", row,
        ], legacy_limit=1)
        self.assertEqual(len(rows), 1)
        self.assertEqual(skipped["at limit"], 1)

    def test_incomplete_or_impossible_data_rejected(self):
        header = "VK PASSES count=2 limit=1024"
        row = "VK PASS 0 1x1 c0 d1 draws=1 us=10 stencil_color=0 stencil_depth=0"
        rows, skipped = summarize([
            header, row, row, header, row,
            "VK PASS 1 2x2 c0 d1 draws=1 us=9 stencil_color=8 stencil_depth=0",
            header, row, "VK PASS 1 10x20 c1",
        ])
        self.assertEqual(rows, [])
        self.assertEqual(skipped["incomplete"], 3)

    def test_query_limit_and_draw_filter(self):
        row = "VK PASS 0 1x1 c0 d1 draws=8 us=10 stencil_color=0 stencil_depth=8"
        rows, skipped = summarize([
            "VK PASSES count=1 limit=1", row, "VK PASSES count=1 limit=2", row,
        ], min_draws=10)
        self.assertEqual(rows, [])
        self.assertEqual(skipped, {"at limit": 1, "below draw filter": 1})


if __name__ == "__main__":
    unittest.main()
