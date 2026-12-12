"""Inspect local Xbox 360 level package directories without reading or changing the payloads.

Format reference: NFS The Run Explorer by denchik777, fb2_extract.js
https://github.com/denchik777imaginarysecond/nfs-therun-frostbite2-tools
"""
import argparse
import bisect
import sys
from itertools import accumulate
from pathlib import Path


def bundles(path):
    raw = path.read_bytes()
    if len(raw) < 557 or raw[:4] not in (b'\0\xd1\xce\0', b'\0\xd1\xce\1'):
        raise ValueError(f"{path}: unexpected container")
    data = bytes(x ^ 123 ^ raw[296 + i % 257] for i, x in enumerate(raw[556:]))
    pos = 0

    def take(count):
        nonlocal pos
        start = pos
        pos += count
        if pos > len(data):
            raise ValueError(f"{path}: truncated object at {start}")
        return data[start:pos]

    def length():
        value = 0
        for shift in range(0, 35, 7):
            digit = take(1)[0]
            value |= (digit & 127) << shift
            if digit < 128:
                return value
        raise ValueError(f"{path}: invalid length at {pos}")

    def entry(level):
        if level > 24:
            raise ValueError(f"{path}: excessive nesting")
        tag = take(1)[0]
        if not tag:
            return None
        name = b'' if tag & 128 else take(data.index(0, pos) - pos + 1)[:-1]
        kind = tag & 31
        if kind in (1, 2):
            size = length()
            end = pos + size
            values = []
            while (item := entry(level + 1)) is not None:
                values.append(item)
            if pos != end:
                raise ValueError(f"{path}: expected end {end}, read {pos}")
            value = [v for _, v in values] if kind == 1 else dict(values)
        elif kind in (8, 9):
            value = int.from_bytes(take(4 if kind == 8 else 8), "little", signed=True)
        elif kind == 7:
            value = take(length()).removesuffix(b'\0').decode('latin-1')
        elif kind == 19:
            value = take(length())
        elif kind in (6, 15, 16):
            value = take({6: 1, 15: 16, 16: 20}[kind])
        else:
            raise ValueError(f"{path}: unsupported field {kind} at {pos}")
        return name, value

    root = entry(0)
    if not root or not isinstance(root[1], dict) or not isinstance(root[1].get(b'bundles'), list):
        raise ValueError(f"{path}: missing bundle list")
    if pos != len(data):
        raise ValueError(f"{path}: unexpected trailer")
    for item in root[1][b'bundles']:
        name, start, size = item[b'id'], item[b'offset'], item[b'size']
        if (not isinstance(name, str) or not isinstance(start, int) or
                not isinstance(size, int) or min(start, size) < 0):
            raise ValueError(f"{path}: invalid bundle")
        yield name, start, size


def logical_blocks(path):
    """Return logical block ends. XCTD offsets include the header in the first block."""
    with path.open('rb') as stream:
        header = stream.read(16)
        if header[:4] != b'\x0f\xf5\x12\xed':
            return [path.stat().st_size], None
        if len(header) != 16:
            raise ValueError(f"{path}: truncated XCTD header")
        flags = int.from_bytes(header[12:], 'big')
        stride = 32768 << ((flags >> 4) & 3)
        count = (flags >> 6) & 65535
        bits = 32 if flags & 0xC00000 else 20
        if count == 0 or count != (path.stat().st_size + stride - 1) // stride:
            raise ValueError(f"{path}: inconsistent XCTD block count")
        table_bytes = (count * bits + 31) // 32 * 4
        table = stream.read(table_bytes)
        if len(table) != table_bytes:
            raise ValueError(f"{path}: truncated XCTD index")
    lengths = []
    for i in range(count):
        start, extra = divmod(i * bits, 8)
        width = (bits + extra + 7) // 8
        packed = int.from_bytes(table[start:start+width], 'big')
        size = (packed >> (8 * width - extra - bits)) & ((1 << bits) - 1)
        if not size:
            raise ValueError(f"{path}: empty block {i}")
        lengths.append(size)
    return list(accumulate(lengths)), stride


def inspect(toc):
    ends, stride = logical_blocks(toc.with_suffix('.sb'))
    for name, pos, size in bundles(toc):
        if pos + size > ends[-1]:
            raise ValueError(f"{toc}: bundle outside logical stream")
        blocks = "-"
        if stride and size:
            first = bisect.bisect_right(ends, pos)
            last = bisect.bisect_left(ends, pos + size)
            blocks = f"{first}-{last}"
        yield name, pos, size, blocks


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('search', nargs='?', default='', help="case-insensitive part of a bundle ID")
    parser.add_argument('--root', type=Path,
                        default=Path(__file__).resolve().parents[1] / 'pc/assets/Data/Xenon')
    args = parser.parse_args()
    files = sorted(args.root.rglob("*.toc"))
    if not files:
        parser.error(f"No .toc files under {args.root}")
    total = matched = 0
    print("toc\tbundle\tlogical_offset\tlength\txctd_blocks")
    try:
        for path in files:
            for name, pos, size, blocks in inspect(path):
                total += 1
                if args.search.casefold() in name.casefold():
                    print(path.relative_to(args.root).as_posix(), name, pos, size, blocks, sep="\t")
                    matched += 1
    except (OSError, ValueError, KeyError, TypeError) as error:
        parser.error(f"{path}: {error}")
    print(f"{matched} matches in {total} bundles across {len(files)} indexes", file=sys.stderr)


if __name__ == "__main__":
    main()
