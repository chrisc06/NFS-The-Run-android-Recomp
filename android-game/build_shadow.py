"""Rebuild or check the fused shadow shader with the NDK shader-tools directory."""
import argparse
import os
from pathlib import Path
import struct
import subprocess
import tempfile


def build(tools, shaders):
    suffix = ".exe" if os.name == "nt" else ""
    with tempfile.TemporaryDirectory() as tmp:
        binary = Path(tmp) / "shadow.spv"
        subprocess.run([tools / ("glslc" + suffix), "--target-env=vulkan1.0", "-O",
                        "-fshader-stage=compute", shaders / "shadow_resolve.comp.glsl",
                        "-o", binary], check=True)
        subprocess.run([tools / ("spirv-val" + suffix), "--target-env", "vulkan1.0", binary],
                       check=True)
        words = [f"0x{v:08X}" for v, in struct.iter_unpack("<I", binary.read_bytes())]

    lines = ["// Generated from shadow_resolve.comp.glsl with glslc --target-env=vulkan1.0 -O.",
             "constexpr u32 kShadowResolveCS[] = {"]
    lines.extend("    " + ", ".join(words[i:i+8]) + "," for i in range(0, len(words), 8))
    return "\n".join(lines + ["};", ""])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tools", type=Path, help="NDK shader-tools/<host> (tested with r29)")
    parser.add_argument("--check", action="store_true", help="compare without rewriting the header")
    args = parser.parse_args()
    shaders = Path(__file__).resolve().parents[1] / "rexglue-sdk-source/src/gpu/xenos/shaders"
    header = shaders / "vulkan_spirv/shadow_resolve_cs.h"
    text = build(args.tools, shaders)
    if args.check:
        if header.read_text(encoding="ascii") != text:
            parser.error("compiled SPIR-V differs from the checked-in header")
        print("Shadow shader validated and header matches")
    else:
        header.write_bytes(text.encode("ascii"))


if __name__ == "__main__":
    main()
