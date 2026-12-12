"""Synthetic FB2/XCTD records, no game data required."""

from contextlib import closing, redirect_stderr, redirect_stdout
import hashlib
import io
from pathlib import Path
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from xctd import xctd_metadata as reader


def example_bundle():
    # One top-level object with three scalar fields and a root GUID.
    names = b'Visual\0Enabled\0Slices\0Distance\0'
    fields = b''.join(struct.pack('>IHHII', reader.name_hash(key), kind, 0, offset, 0)
                      for key, kind, offset in [(b'Enabled', 0xC0AD, 8),
                                                (b'Slices', 0xC10D, 12),
                                                (b'Distance', 0xC13D, 16)])
    types = struct.pack('>2I2B3H', reader.name_hash(b'Visual'), 0, 3, 4, 0x35, 20, 0)
    schema = names + fields + types + struct.pack('>III', 0, 1, 0)
    guid = bytes(range(16))
    data = guid + struct.pack('>8xB3xIf12x', 1, 3, 25.5)
    header = struct.pack('>12I', reader.EBX, 80+len(schema), len(data), 0, 0,
                         1, 1, 3, len(names), 0, 0, len(data))
    ebx = header + bytes(16) + guid + schema + data
    path = b'test/sky\0'
    directory = (struct.pack('>8I', reader.BUNDLE, 1, 1, 0, 0, 64, 0, 0) +
                 hashlib.sha1(ebx).digest() + struct.pack('>III', 0, len(ebx), len(ebx)) + path)
    return struct.pack('>I', len(directory)) + directory + ebx


def xctd_header(size):
    return struct.pack('>5I', 0x0FF512ED, 0x01000000, 0, 1 << 6, size << 12)


class MetadataTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        self.sb = self.root / 'example.sb'
        self.payload = example_bundle()

    def test_toc_to_settings(self):
        def obj(tag, contents):
            return tag + bytes([len(contents)+1]) + contents + b'\0'

        item = obj(b'\x82', b'\x07id\0\x06scene\0' + b'\x09offset\0' + bytes(8) +
                   b'\x09size\0' + len(self.payload).to_bytes(8, 'little'))
        root = obj(b'\x82', obj(b'\x01bundles\0', item))
        self.sb.with_suffix('.toc').write_bytes(b'\0\xd1\xce\0' + bytes(552) +
                                                bytes(i ^ 123 for i in root))
        self.sb.write_bytes(xctd_header(len(self.payload)) + bytes(2) + self.payload)
        out = io.StringIO()
        with redirect_stdout(out), redirect_stderr(io.StringIO()):
            reader.main(['--root', str(self.root), '--verify', '--name', 'SKY',
                         '--schema', '^Visual$', '--value', '^Visual[.]'])
        row = out.getvalue().strip().split('\t')
        self.assertEqual(row[:2], ['scene', 'test/sky'])
        self.assertEqual(row[4:], ['Visual', 'Visual.Enabled=true', 'Visual.Slices=3',
                                  'Visual.Distance=25.5'])

    def test_reject_modified_ebx_and_short_block(self):
        self.sb.write_bytes(self.payload[:-1] + b'X')
        with closing(reader.Archive(self.sb)) as arc:
            entry, = reader.entries(arc, 0, arc.length)
            with self.assertRaisesRegex(ValueError, 'digest mismatch'):
                reader.verify(arc, entry)
        self.sb.write_bytes(xctd_header(10) + b'\0\x20bad')
        with closing(reader.Archive(self.sb)) as arc:
            with self.assertRaisesRegex(ValueError, 'invalid frame'):
                arc.read(0, 1)

    @unittest.skipUnless((reader.ROOT / 'out/xctd/read_lzx.dll').is_file(), 'optional SDK adapter')
    def test_lzx_stored_frame(self):
        # No E8 translation, stored block, 24-bit length, repeated offsets.
        word = (3 << 28) | (len(self.payload) << 4)
        lzx = struct.pack('<HHIII', word >> 16, word & 65535, 1, 1, 1) + self.payload
        self.sb.write_bytes(xctd_header(len(self.payload)) + struct.pack('>H', len(lzx)) + lzx)
        with closing(reader.Archive(self.sb)) as arc:
            self.assertEqual(arc.read(0, arc.length), self.payload)


if __name__ == '__main__':
    unittest.main()
