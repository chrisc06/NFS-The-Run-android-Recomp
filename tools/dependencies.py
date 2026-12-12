"""Check bundled SDK sources offline, or fetch missing dependency checkouts."""
import argparse
import configparser
import json
from pathlib import Path
import subprocess

TOOLS = Path(__file__).resolve().parent
SDK = TOOLS.parent / "rexglue-sdk-source"


def git(folder, *args, **kwargs):
    return subprocess.run(["git", "-c", "core.longpaths=true", "-C", folder, *args],
                          check=True, **kwargs)


def checkout(path, url, revision, local_sdk):
    dest = SDK / path
    new_checkout = not (dest / ".git").exists()
    if new_checkout:
        if dest.exists() and any(dest.iterdir()):
            raise SystemExit(f"Refusing to overwrite {dest}. Expected a Git checkout.")
        if local_sdk:
            # Clone the committed version only. The local SDL change is applied below.
            git(SDK, "clone", "-q", "--no-checkout", local_sdk / path, dest)
            git(dest, "remote", "set-url", "origin", url)
        else:
            git(SDK, "init", "-q", dest)
            git(dest, "remote", "add", "origin", url)
    head = subprocess.run(["git", "-C", dest, "rev-parse", "--verify", "HEAD"],
                          capture_output=True, text=True)
    if new_checkout or head.returncode:
        if not (new_checkout and local_sdk):
            git(dest, "fetch", "-q", "--depth=1", "origin", revision)
        git(dest, "checkout", "-q", "--detach", revision)
    elif head.stdout.strip() != revision:
        raise SystemExit(f"{path} has a different HEAD. Expected {revision}. Check local changes first.")
    if (dest / ".gitmodules").exists():
        options = []
        if local_sdk and path == "thirdparty/simde":
            options = ["-c", "protocol.file.allow=always", "-c",
                       f"submodule.munit.url={local_sdk / path / 'test/munit'}"]
        git(dest, *options, "submodule", "update", "--init", "--recursive", "--depth=1")


# Folders with no .git entry are normal in a source ZIP. Never try to
# initialize or overwrite a populated directory from that archive.
SOURCE_FILES = {
    "FFmpeg": "libavcodec/avcodec.h",
    "excrypt": "src/excrypt.h",
    "imgui": "imgui.h",
    "libmspack": "libmspack/mspack/mspack.h",
    "simde": "simde/simde-common.h",
    "tlsf": "tlsf.h",
    "xxHash": "xxhash.h",
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--local-sdk", type=Path, help="Reuse a matching recursive SDK checkout")
    args = parser.parse_args()
    local = args.local_sdk.resolve() if args.local_sdk else None
    modules = configparser.ConfigParser(interpolation=None)
    modules.read(SDK / ".gitmodules", encoding="utf-8")
    pins = json.loads((TOOLS / "dependencies.json").read_text(encoding="utf-8"))
    for path, revision in pins.items():
        dest = SDK / path
        if not (dest / ".git").exists() and dest.is_dir() and any(dest.iterdir()):
            source = dest / SOURCE_FILES.get(dest.name, "CMakeLists.txt")
            if not source.is_file():
                raise SystemExit(f"Incomplete source folder. Restore {source} from the archive.")
            continue
        url = modules[f'submodule "{path}"']["url"]
        print(path, revision[:12], flush=True)
        checkout(path, url, revision, local)
    sdl = SDK / "thirdparty/sdl3"
    patch = TOOLS / "sdl-android.patch"
    if not (SDK / "thirdparty/simde/test/munit/munit.c").is_file():
        raise SystemExit("Missing SIMDe test dependency. Restore thirdparty/simde/test/munit.")
    if not (sdl / ".git").exists():
        git(SDK.parent, "apply", "--no-index", "--reverse", "--check",
            "--directory=rexglue-sdk-source/thirdparty/sdl3", patch)
        print(f"Verified sources for {len(pins)} dependencies and the bundled SDL Android fix.")
        return
    applied = subprocess.run(["git", "-C", sdl, "apply", "--reverse", "--check", patch],
                             capture_output=True)
    if applied.returncode:
        git(sdl, "apply", patch)
    print(f"Ready. Checked {len(pins)} dependencies and the SDL Android patch.")


if __name__ == "__main__":
    main()
