"""List Xbox 360 EBX paths, authored settings and logical offsets without writing assets.

From the project root on Windows with 64-bit Python and Clang/LLD:
  ./tools/xctd/build.ps1 -Clang clang.exe
  python tools/xctd/xctd_metadata.py --archive FrontEnd --name menu_mainmenu --schema UITree
  python tools/xctd/xctd_metadata.py --archive Level_0100 --name /visenv/ --value ShadowmapSlice --verify
  python tools/xctd/xctd_metadata.py --summary --verify

Filters are case-insensitive regular expressions. Output is tab-separated.
Missing fields are unspecified, and runtime overrides can change the stored values.
"""
import argparse
from bisect import bisect_right
from contextlib import closing
import ctypes
import hashlib
from functools import lru_cache
from dataclasses import dataclass
from pathlib import Path
import re
import struct
import sys


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE.parent))
import level_bundles

BUNDLE = 0x970D1C13
EBX = 0x0FB2D1CE


def check(ok, message):
    if not ok:
        raise ValueError(message)


def read_exact(file, n):
    data = file.read(n)
    check(len(data) == n, "unexpected physical EOF")
    return data


@lru_cache(maxsize=1)
def lzx_decoder():
    try:
        lib = ctypes.CDLL(str(ROOT / "out/xctd/read_lzx.dll"))
    except OSError as exc:
        raise OSError("Build the LZX adapter with tools/xctd/build.ps1 first") from exc
    decode = lib.read_lzx
    decode.argtypes = [ctypes.c_char_p, ctypes.c_uint, ctypes.c_char_p,
                       ctypes.c_uint, ctypes.c_int]
    decode.restype = ctypes.c_int
    return decode


class Archive:
    """Map the logical TOC offsets to physical XCTD blocks, with a one-block cache."""

    def __init__(self, path):
        ends, self.block_size = level_bundles.logical_blocks(path)
        self.length = ends[-1]
        self.physical = path.stat().st_size
        self.offsets = [0] + ends
        self.cached = -1
        self.file = path.open("rb")
        if self.block_size:
            try:
                _, version, _, flags = struct.unpack(">4I", read_exact(self.file, 16))
                check(version == 0x01000000, "unknown XCTD version")
                bits = 32 if flags & 0xC00000 else 20
                self.first = 16 + ((len(ends)*bits+31)//32)*4
                check(self.first < self.block_size, "XCTD table overflow")
            except Exception:
                self.close()
                raise

    def close(self):
        self.file.close()

    def block(self, i):
        if self.cached != i:
            start = i*self.block_size if i else self.first
            end = min((i+1)*self.block_size, self.physical)
            self.file.seek(start)
            data = read_exact(self.file, end-start)
            expected = self.offsets[i+1] - self.offsets[i]
            check(expected <= 64 * 1024**2, f"invalid block {i} size {expected}")
            # Raw blocks have a zero frame tag and consume the full remainder.
            if data[:2] == bytes(2):
                check(expected == len(data)-2, f"invalid raw block {i} size")
                self.buffer = data[2:]
                self.cached = i
                return self.buffer
            stream = bytearray()
            pos = 0
            remaining = expected
            # Xbox framing. The index supplies the last partial frame length.
            while remaining > 0:
                check(pos+2 <= len(data), f"block {i} short frame header")
                if data[pos] == 255:
                    check(pos+5 <= len(data), f"block {i} short final frame")
                    raw, packed = struct.unpack_from(">HH", data, pos+1)
                    pos += 5
                else:
                    raw = min(remaining, 32768)
                    packed = struct.unpack_from(">H", data, pos)[0]
                    pos += 2
                check(0 < raw <= min(remaining, 32768) and 0 < packed <= len(data)-pos,
                      f"block {i} invalid frame {packed} at {pos}/{len(data)}")
                frame = data[pos:pos+packed]
                # XMem omits the pad after an odd stored LZX block. libmspack
                # expects it just before the following compressed block.
                if packed % 2 and packed >= 16:
                    hi, lo = struct.unpack_from("<HH", frame)
                    word = (hi << 16) | lo
                    shift = 5 if stream else 4
                    kind = (word >> (shift+24)) & 7
                    split = 16 + ((word >> shift) & 0xFFFFFF)
                    # A trailing odd stored block instead needs alignment at
                    # the frame boundary before the next LZX block.
                    if kind != 3:
                        split = packed
                    if split % 2 and split <= packed:
                        frame = frame[:split] + bytes(1) + frame[split:]
                stream.extend(frame)
                pos += packed
                remaining -= raw
            check(not any(data[pos:]), f"block {i} trailing bytes {len(data)-pos}")
            output = ctypes.create_string_buffer(expected)
            status = lzx_decoder()(bytes(stream), len(stream), output, expected, 17)
            check(status == 0, f"block {i} LZX error {status}")
            self.buffer = output.raw
            self.cached = i
        return self.buffer

    def read(self, offset, length):
        check(0 <= offset <= self.length and 0 <= length <= self.length - offset,
              f"invalid range {offset}+{length}, logical length {self.length}")
        if not self.block_size:
            self.file.seek(offset)
            return read_exact(self.file, length)
        parts = []
        while length:
            i = bisect_right(self.offsets, offset) - 1
            n = min(length, self.offsets[i+1]-offset)
            start = offset - self.offsets[i]
            parts.append(self.block(i)[start:start+n])
            offset += n
            length -= n
        return b"".join(parts)


@dataclass(frozen=True)
class Entry:
    name: str
    offset: int
    stored: int
    size: int
    digest: bytes


def entries(archive, offset, length):
    check(36 <= length <= archive.length-offset, "invalid bundle length")
    h = struct.unpack(">9I", archive.read(offset, 36))
    header, magic, total, ebx, res, chunks, strings, _, _ = h
    check(magic == BUNDLE and total == ebx+res+chunks,
          f"unexpected FB2 header {magic:08x}, total {total}")
    check(32 + 20*total + 12*(ebx+res) <= strings <= header <= min(length-4, 64*1024**2),
          f"invalid FB2 metadata length {header}")
    metadata = archive.read(offset+4, header)
    data = offset+4+header
    for i in range(ebx):
        rel, stored, size = struct.unpack_from(">3I", metadata, 32+20*total+12*i)
        start = strings+rel
        end = metadata.find(b"\0", start)
        check(start < end <= header, "invalid EBX name offset")
        name = metadata[start:end].decode("utf-8")
        check(0 < stored <= offset+length-data, f"{name} exceeds bundle")
        yield Entry(name, data, stored, size, metadata[32+20*i:52+20*i])
        data += stored


def name_hash(raw):
    result = 5381
    for byte in raw:
        result = (result*33 ^ byte) & 0xFFFFFFFF
    return result


def metadata(archive, entry, schema_pattern, value_pattern):
    """List names and selected top-level scalar fields, never string or payload data."""
    check(entry.stored == entry.size and entry.size >= 80, "unsupported compressed EBX")
    h = struct.unpack(">12I", archive.read(entry.offset, 48))
    start = 80 + h[3]*32
    fields = start + h[8]
    types = fields + h[7]*16
    groups = types + h[6]*16
    check(h[0] == EBX and groups+h[5]*12 <= h[1] <= entry.size and h[8] <= 4*1024**2,
          f"invalid EBX header at {entry.offset}, magic {h[0]:08x}")
    words = archive.read(entry.offset+start, h[8]).split(b"\0")
    names = {name_hash(word):word.decode("utf-8") for word in words if word}
    result = []
    if schema_pattern:
        result = [s for s in names.values() if schema_pattern.search(s)]
        if not result:
            return []
    if not value_pattern:
        return result

    # Xbox's first field offset addresses 32-bit instances. The second offset
    # describes a different layout. GUIDs precede instances and are not fields.
    formats = {0xC0AD: "B", 0xC10D: "I", 0xC13D: "f"}
    data = h[1] + h[9]
    end = data + h[11]
    check(end <= entry.size and end <= 16*1024**2, "invalid EBX instance data")
    raw = archive.read(entry.offset, end)
    matches = []
    root_found = False
    for group in range(h[5]):
        _, count, tid = struct.unpack_from(">III", raw, groups+12*group)
        check(tid < h[6], "invalid type reference")
        key, first, n, align, _, size, _ = struct.unpack_from(">2I2B3H", raw, types+16*tid)
        check(first+n <= h[7] and 0 < align <= 128 and not (align & (align-1)),
              "invalid EBX type layout")
        cls = names.get(key, "")
        for i in range(count):
            # On Xenon these records are packed. The declared runtime alignment
            # does not insert extra bytes between records in the EBX.
            root_found |= raw[data:data+16] == raw[64:80]
            data += 16
            check(data+size <= end, "invalid EBX instance range")
            check(raw[data:data+8] == bytes(8), "unrecognized instance header")
            for j in range(first, first+n):
                fk, code, _, offset, _ = struct.unpack_from(">IHHII", raw, fields+16*j)
                if code not in formats or not cls or fk not in names:
                    continue
                label = f"{cls}.{names[fk]}"
                if not value_pattern.search(label):
                    continue
                fmt = ">" + formats[code]
                check(offset+struct.calcsize(fmt) <= size, "field outside EBX object")
                v = struct.unpack_from(fmt, raw, data+offset)[0]
                if code == 0xC0AD:
                    check(v in (0, 1), f"non-boolean {label}")
                    v = "true" if v else "false"
                elif code == 0xC13D:
                    v = format(v, ".7g")
                suffix = f"[{i}]" if count > 1 else ""
                matches.append(f"{label}{suffix}={v}")
            data += size
    check(root_found, "root instance missing")
    check(0 <= end-data <= 16 and not any(raw[data:end]), "unrecognized EBX instance padding")
    return result+matches if matches else []


def verify(archive, entry):
    check(entry.stored == entry.size, f"{entry.name}: compressed EBX digest unsupported")
    sha = hashlib.sha1()
    for part in range(0, entry.size, 65536):
        sha.update(archive.read(entry.offset+part, min(65536, entry.size-part)))
    check(sha.digest() == entry.digest, f"{entry.name}: EBX digest mismatch")


def pattern(text):
    try:
        return re.compile(text, re.I)
    except re.error as exc:
        raise argparse.ArgumentTypeError(str(exc)) from exc


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--root", type=Path, default=ROOT / "pc/assets/Data/Xenon",
                        help="Xbox Data/Xenon directory")
    parser.add_argument("--archive", type=pattern, default=".", help="TOC filename")
    parser.add_argument("--bundle", type=pattern, default=".", help="bundle ID")
    parser.add_argument("--name", type=pattern, default=".", help="EBX path")
    parser.add_argument("--schema", type=pattern, help="type or field names")
    parser.add_argument("--value", type=pattern, help="Class.Field (top-level bool, uint32, float)")
    parser.add_argument("--verify", action="store_true", help="check matched EBX bytes against the bundle SHA-1")
    parser.add_argument("--summary", action="store_true", help="print counts per bundle")
    args = parser.parse_args(argv)
    archives = bundles = seen = hits = 0
    for toc in sorted(args.root.rglob("*.toc")):
        if not args.archive.search(toc.name):
            continue
        bundle = ""
        try:
            jobs = sorted((offset, size, name) for name, offset, size in level_bundles.bundles(toc)
                          if args.bundle.search(name))
            if not jobs:
                continue
            archives += 1
            with closing(Archive(toc.with_suffix(".sb"))) as arc:
                for base, size, bundle in jobs:
                    bundles += 1
                    count = matches = 0
                    for ent in entries(arc, base, size):
                        count += 1
                        seen += 1
                        if not args.name.search(ent.name):
                            continue
                        fields = []
                        if args.schema or args.value:
                            fields = metadata(arc, ent, args.schema, args.value)
                            if not fields:
                                continue
                        if args.verify:
                            verify(arc, ent)
                        matches += 1
                        hits += 1
                        if not args.summary:
                            print(bundle, ent.name, ent.offset, ent.size, *fields, sep="\t")
                    if args.summary:
                        print(bundle, count, matches, sep="\t")
        except (OSError, ValueError, KeyError, TypeError, struct.error) as exc:
            parser.error(f"{toc} {bundle}: {exc}")
    if not bundles:
        parser.error(f"No matching bundles under {args.root}")
    print(f"{archives} archives, {bundles} bundles, {seen} EBX, {hits} matches", file=sys.stderr)


if __name__ == "__main__":
    main()
