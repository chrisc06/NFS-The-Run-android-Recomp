"""Rebuild or check the fused resolve shaders with the NDK shader-tools directory."""
import argparse
import os
from pathlib import Path
import struct
import subprocess
import tempfile


def build(tools, shaders, stem, symbol):
    suffix = ".exe" if os.name == "nt" else ""
    with tempfile.TemporaryDirectory() as tmp:
        binary = Path(tmp) / "shadow.spv"
        subprocess.run([tools / ("glslc" + suffix), "--target-env=vulkan1.0", "-O",
                        "-fshader-stage=compute", shaders / f"{stem}.comp.glsl",
                        "-o", binary], check=True)
        subprocess.run([tools / ("spirv-val" + suffix), "--target-env", "vulkan1.0", binary],
                       check=True)
        words = [f"0x{v:08X}" for v, in struct.iter_unpack("<I", binary.read_bytes())]

    lines = [f"// Generated from {stem}.comp.glsl with glslc --target-env=vulkan1.0 -O.",
             f"constexpr u32 {symbol}[] = {{"]
    lines.extend("    " + ", ".join(words[i:i+8]) + "," for i in range(0, len(words), 8))
    return "\n".join(lines + ["};", ""])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tools", type=Path, help="NDK shader-tools/<host> (tested with r29)")
    parser.add_argument("--check", action="store_true", help="compare without rewriting the header")
    args = parser.parse_args()
    shaders = Path(__file__).resolve().parents[1] / "rexglue-sdk-source/src/gpu/xenos/shaders"
    for stem, symbol in (("shadow_resolve", "kShadowResolveCS"),
                         ("scene_color_resolve", "kSceneColorResolveCS"),
                         ("scene_half_resolve", "kSceneHalfResolveCS"),
                         ("post_resolve", "kPostResolveCS"),
                         ("hdr_resolve", "kHdrResolveCS"),
                         ("scene_reload", "kSceneReloadCS"),
                         ("hdr_reload", "kHdrReloadCS"),
                         ("depth_reload", "kDepthReloadCS")):
        header = shaders / f"vulkan_spirv/{stem}_cs.h"
        text = build(args.tools, shaders, stem, symbol)
        if args.check:
            if header.read_text(encoding="ascii") != text:
                parser.error(f"compiled SPIR-V differs from {header.name}")
            print(f"{stem} validated and header matches")
        else:
            header.write_bytes(text.encode("ascii"))


if __name__ == "__main__":
    main()
