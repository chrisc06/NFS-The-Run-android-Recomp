"""Merge local ReXGlue FBO shader caches for The Run. Requires pip install xxhash.

Pass one or more shaders/shareable directories in preferred preload order.
Example: python tools/merge_shader_seed.py --out android-game/out/shader-seed first second
Use a new output directory. Original caches are never modified.
"""
import argparse
from pathlib import Path
import struct
import tempfile

# Match VulkanPipelineCache::InitializeShaderStorage for this SDK revision.
XSH = "4541094A.xsh"
XPSO = "4541094A.fbo.vk.xpso"
XSH_HEADER = b"XESH" + struct.pack(">I", 0x20261017)
XPSO_HEADER = b"XEPS" + bytes(4) + struct.pack(">I", 0x20260228)
SHADER = struct.Struct("<QI")
PIPELINE = struct.Struct("<QQQQQ28x")


def records(path, header, digest):
    data = path.read_bytes()
    if not data.startswith(header):
        raise ValueError(f"{path} has an incompatible cache header")
    offset = len(header)
    while offset < len(data):
        if header == XSH_HEADER:
            if len(data) - offset < SHADER.size:
                raise ValueError(f"{path} has a truncated shader header at byte {offset}")
            key, flags = SHADER.unpack_from(data, offset)
            # The top bit selects the stage. Only guest microcode is hashed.
            length = SHADER.size + 4 * (flags & 0x7FFFFFFF)
            if length == SHADER.size:
                raise ValueError(f"{path} has an empty shader at byte {offset}")
            prefix = SHADER.size
        else:
            if len(data) - offset < PIPELINE.size:
                raise ValueError(f"{path} has a truncated pipeline at byte {offset}")
            key = PIPELINE.unpack_from(data, offset)[0]
            length, prefix = PIPELINE.size, 8
        record = data[offset:offset + length]
        if len(record) != length or digest(record[prefix:]) != key:
            raise ValueError(f"{path} has a damaged record at byte {offset}")
        yield key, record
        offset += length


def add_unique(target, key, record, path):
    if target.setdefault(key, record) != record:
        raise ValueError(f"{path} conflicts with another record for {key:016X}")


def merge(directories, output, digest):
    if output.exists():
        raise ValueError(f"Choose a new output directory. {output} already exists.")
    shaders, pipelines = {}, {}
    for directory in directories:
        stages = {}
        for key, record in records(directory / XSH, XSH_HEADER, digest):
            add_unique(shaders, key, record, directory / XSH)
            stages[key] = SHADER.unpack_from(record)[1] >> 31
        for key, record in records(directory / XPSO, XPSO_HEADER, digest):
            _, vs, _, ps, ps_mod = PIPELINE.unpack_from(record)
            if stages.get(vs) != 0 or (ps and stages.get(ps) != 1) or (not ps and ps_mod):
                raise ValueError(f"{directory / XPSO} has invalid shader references in {key:016X}")
            add_unique(pipelines, key, record, directory / XPSO)
    if not pipelines:
        raise ValueError("No FBO pipelines found")

    # Publish both files together only after checking every input pair.
    output.parent.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as temp:
        seed = Path(temp) / "seed"
        seed.mkdir()
        (seed / XSH).write_bytes(XSH_HEADER + b"".join(shaders.values()))
        (seed / XPSO).write_bytes(XPSO_HEADER + b"".join(pipelines.values()))
        seed.rename(output)
    print(f"{len(shaders)} shaders and {len(pipelines)} FBO pipelines written to {output}")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--out", type=Path, required=True, help="New directory for the two seed files")
    parser.add_argument("inputs", nargs="+", type=Path, help="Local shaders/shareable directories")
    args = parser.parse_args()
    try:
        from xxhash import xxh3_64_intdigest
    except ImportError:
        parser.error("Install the optional dependency with python -m pip install xxhash")
    try:
        merge(args.inputs, args.out, xxh3_64_intdigest)
    except (ValueError, OSError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
