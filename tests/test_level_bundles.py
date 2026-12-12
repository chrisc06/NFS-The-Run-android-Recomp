"""Synthetic directory/index fixtures, no retail assets required."""

import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from level_bundles import inspect, logical_blocks


class LevelBundleTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.toc = Path(folder.name) / "Example.toc"
        self.sb = self.toc.with_suffix('.sb')

    def make_toc(self, offset, size):
        def obj(tag, contents):
            return tag + bytes([len(contents) + 1]) + contents + b'\0'

        item = obj(b'\x82', b'\x07id\0\x06scene\0' +
                   b'\x09offset\0' + offset.to_bytes(8, 'little') +
                   b'\x09size\0' + size.to_bytes(8, 'little'))
        root = obj(b'\x82', obj(b'\x01bundles\0', item))
        self.toc.write_bytes(b'\0\xd1\xce\0' + bytes(552) + bytes(i ^ 123 for i in root))

    def make_sb(self, width):
        flags = (3 << 6) | (1 << 22 if width == 32 else 0)
        packed = (16 << (width * 2)) | (23 << width) | 11
        padded_bits = (3 * width + 31) // 32 * 32
        table = (packed << (padded_bits - 3 * width)).to_bytes(padded_bits // 8, 'big')
        with self.sb.open('wb') as stream:
            stream.write(b'\x0f\xf5\x12\xed' + bytes(8) + flags.to_bytes(4, 'big') + table)
            stream.truncate(65560)

    def test_exact_and_cross_block_ranges(self):
        for width in (20, 32):
            with self.subTest(width=width):
                self.make_sb(width)
                self.assertEqual(logical_blocks(self.sb), ([16, 39, 50], 32768))
                self.make_toc(16, 23)
                self.assertEqual(list(inspect(self.toc)), [('scene', 16, 23, '1-1')])
                self.make_toc(15, 25)
                self.assertEqual(list(inspect(self.toc)), [('scene', 15, 25, '0-2')])
                self.make_toc(39, 12)
                with self.assertRaises(ValueError):
                    list(inspect(self.toc))

    def test_plain_stream(self):
        self.sb.write_bytes(bytes(200))
        self.make_toc(150, 50)
        self.assertEqual(list(inspect(self.toc)), [('scene', 150, 50, '-')])

    def test_truncation(self):
        self.make_toc(0, 20)
        self.make_sb(20)
        self.toc.write_bytes(self.toc.read_bytes()[:-1])
        with self.assertRaises(ValueError):
            list(inspect(self.toc))
        self.sb.write_bytes(self.sb.read_bytes()[:18])
        with self.assertRaises(ValueError):
            logical_blocks(self.sb)


if __name__ == '__main__':
    unittest.main()
