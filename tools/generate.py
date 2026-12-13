"""Regenerate the four Xbox modules and restore the port's hand-written changes."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess

from block_vectors import specialize

VECTORS = "pc/generated/nfs_main/nfs_the_run_recomp.243.cpp"
TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
PC = ROOT / "pc"
XEX = {
    "Default.xex": "11bb2f832ee67bb6fb4a45df7a82732af7036b56141bd5d9bb94e4e754911c2c",
    "Engine.BuildInfo.xex": "56af788113a973032d12f7d541657bbb00faa25592af2cafef3f16883e41537e",
    "NFS.Main.xex": "333d5b732ecad76eb59eea107b30202461a12d6267a98d5b32692f12bc788b80",
    "NFS.Splash.xex": "f7a13d91a41c2eb43a1cfcb78f3c825c4c53bdc9f4f8f482da7862bccbc6784f",
}


def digest(path):
    if not path.is_file():
        raise SystemExit(f"Missing {path}. See docs/build.md.")
    data = path.read_bytes()
    if path.suffix == ".cpp":
        data = data.replace(b"\r\n", b"\n")
    return hashlib.sha256(data).hexdigest()


def generate(tool):
    exe = shutil.which(tool)
    if not exe:
        raise SystemExit("Pass --rexglue with the path to the ReXGlue 0.13.1 executable.")
    for name, expected in XEX.items():
        if digest(PC / "assets" / name) != expected:
            raise SystemExit(f"{name} does not match the tested European release (264F3B05).")
    # Keep functions in their tested translation units even on a clean build.
    for seed in sorted((TOOLS / "partitions").glob("*/codegen.partition.json")):
        dest = PC / "generated" / seed.parent.name / seed.name
        dest.parent.mkdir(parents=True, exist_ok=True)
        if dest.exists() and digest(dest) != digest(seed):
            raise SystemExit(f"Unexpected {dest}. Move pc/generated aside before regenerating.")
        if not dest.exists():
            shutil.copyfile(seed, dest)
    subprocess.run([Path(exe).resolve(), "codegen", "nfs_the_run_manifest.toml"], cwd=PC, check=True)


def apply_fixes():
    # A cached build can contain both unchanged (patched) and newly emitted files.
    files = json.loads((TOOLS / "guest-files.json").read_text(encoding="utf-8"))
    todo = []
    for name, (original, patched) in files.items():
        current = digest(ROOT / name)
        if current == original:
            todo.append(name)
        elif current != patched:
            raise SystemExit(f"Unexpected edits in {name}. Back them up before regenerating.")
    # Generate the two long ARM64 transforms from the local input instead of
    # embedding copies of the game routines in guest.patch.
    if VECTORS in todo:
        unit = ROOT / VECTORS
        data = specialize(unit.read_text(encoding="utf-8")).encode("utf-8")
        if hashlib.sha256(data).hexdigest() != files[VECTORS][1]:
            raise SystemExit(f"Unexpected vector transform output for {VECTORS}.")
        unit.write_bytes(data)
    includes = ["--include=" + name for name in todo if name != VECTORS]
    if includes:
        cmd = ["git", "-c", "core.autocrlf=false", "apply", "--no-index",
               "--whitespace=nowarn", *includes, TOOLS / "guest.patch"]
        subprocess.run(cmd, check=True, cwd=ROOT)
    for name in todo:
        if digest(ROOT / name) != files[name][1]:
            raise SystemExit(f"Patch verification failed for {name}.")
    print(f"Verified {len(files)} modified translation units. Patched {len(todo)} this run.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rexglue", default="rexglue", help="Path to the ReXGlue 0.13.1 CLI")
    parser.add_argument("--apply-only", action="store_true", help="Restore fixes after CMake codegen")
    args = parser.parse_args()
    if not args.apply_only:
        generate(args.rexglue)
    apply_fixes()
