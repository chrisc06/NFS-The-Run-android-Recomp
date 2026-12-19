import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from vulkan_passes import summarize


class PassTests(unittest.TestCase):
    def test_shader_pair_timing_requires_matching_pass_and_complete_batch(self):
        pair = ("00000000000000FE", "0000000000000A00")
        tag = f"VK HALF_RES_DRAW pass=0 ps0={pair[0]} ps1={pair[1]} us=840"
        head = "VK PASSES count=1 limit=1024"
        row = "VK PASS 0 512x280 c1 d1 draws=2 us=840"
        samples = {}
        rows, skipped = summarize([
            head, tag, "unrelated log", row,
            head, tag, row.replace("840", "841"),
            head, tag, row.replace("280", "288"),
            head, tag.replace("pass=0", "pass=1"), row,
            head, tag, head, row,
            "VK PASSES count=2 limit=1024", tag, row,
            head, tag, row.replace("draws=2", "draws=1"),
        ], min_draws=2, shader_times=samples)
        self.assertEqual(len(rows), 5)
        self.assertEqual(skipped, {"incomplete": 2, "below draw filter": 1})
        self.assertEqual(samples, {pair: [840]})

    def test_gap_times_copy_totals_and_per_batch_peaks(self):
        rows, skipped = summarize([
            "I/rex: VK PASSES count=3 limit=1024 tail_us=42",
            "I/rex: VK PASS 0 640x360 c0 d1 draws=9 us=2409 gap_us=672 "
            "stencil_color=0 stencil_depth=8 bar=1 cb=0/0B c2i=0/px0 disp=0/g0 geom=0/0B",
            "VK PASS 1 1024x576 c1 d0 draws=2000 us=201 gap_us=207 "
            "stencil_color=3 stencil_depth=0 bar=4 cb=1/1048576B c2i=1/px1048576 "
            "disp=1/g512 geom=2/4096B",
            "VK PASS 2 1024x576 c1 d0 draws=11 us=50 gap_us=5 "
            "stencil_color=0 stencil_depth=0 bar=3 cb=2/8192B c2i=2/px256 "
            "disp=3/g1024 geom=1/128B",
        ], min_draws=2000)
        self.assertFalse(skipped)
        batch, = rows
        self.assertEqual(batch["pass_us"], 2660)
        self.assertEqual(batch["with_stencil_us"], 2610)
        self.assertEqual(batch["first_gap_us"], 672)
        self.assertEqual(batch["inter_pass_us"], 212)
        self.assertEqual(batch["tail_us"], 42)
        self.assertEqual(batch["barriers"], 8)
        self.assertEqual(batch["buffer_regions"], 3)
        self.assertEqual(batch["buffer_bytes"], 1056768)
        self.assertEqual(batch["image_regions"], 3)
        self.assertEqual(batch["max_image_pixels"], 1048576)
        self.assertEqual(batch["dispatches"], 4)
        self.assertEqual(batch["max_dispatch_groups"], 1024)
        self.assertEqual(batch["geometry_regions"], 3)
        self.assertEqual(batch["geometry_bytes"], 4224)

    def test_unknown_gaps_are_distinct_from_zero(self):
        old = "VK PASS 0 1x1 c1 d0 draws=2 us=10 stencil_color=0 stencil_depth=0"
        rows, skipped = summarize([
            "VK PASSES count=1", old,
            "VK PASSES count=1 limit=1024 tail_us=0",
            "VK PASS 0 1x1 c1 d0 draws=2 us=10 gap_us=0 stencil_color=0 stencil_depth=0 "
            "bar=0 cb=0/0B c2i=0/px0 disp=0/g0 geom=0/0B",
        ])
        self.assertFalse(skipped)
        legacy, current = rows
        for key in ("first_gap_us", "buffer_bytes", "tail_us"):
            self.assertNotIn(key, legacy)
            self.assertIn(key, current)
            self.assertEqual(current[key], 0)

    def test_truncated_or_impossible_gap_rows_rejected(self):
        header = "VK PASSES count=1 limit=1024 tail_us=6"
        row = ("VK PASS 0 1x1 c1 d0 draws=1 us=10 gap_us=2 stencil_color=1 stencil_depth=0 "
               "bar=1 cb=1/128B c2i=0/px0 disp=0/g0 geom=0/0B")
        for bad in (row.split(" bar=")[0], row[:-1], row.replace(" gap_us=2", ""),
                    row.replace("stencil_color=1", "stencil_color=2")):
            with self.subTest(row=bad):
                rows, skipped = summarize([header, bad])
                self.assertEqual(rows, [])
                self.assertEqual(skipped, {"incomplete": 1})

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
