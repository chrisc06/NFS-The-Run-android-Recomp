"""Run the terrain readback test against a built APK without installing it."""

import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile
import uuid
import zipfile


ROOT = Path(__file__).resolve().parents[1]
SDK = ROOT / "rexglue-sdk-source"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--serial", required=True, help="device from adb devices")
    parser.add_argument("apk", type=Path)
    args = parser.parse_args()
    android = Path(os.environ["ANDROID_HOME"])
    ndk = Path(os.environ.get("ANDROID_NDK_HOME") or android / "ndk/29.0.14206865")
    compiler = ndk / "toolchains/llvm/prebuilt/windows-x86_64/bin/clang++.exe"

    def adb(*command, capture=True):
        result = subprocess.run(
            [android / "platform-tools/adb.exe", "-s", args.serial, *command],
            timeout=30, text=True, check=True, stdout=subprocess.PIPE if capture else None,
        )
        return result.stdout

    with tempfile.TemporaryDirectory() as work:
        library = Path(work) / "librexbase.so"
        test = Path(work) / "verify"
        with zipfile.ZipFile(args.apk) as package:
            library.write_bytes(package.read("lib/arm64-v8a/librexbase.so"))
        subprocess.run([
            compiler, "--target=aarch64-linux-android33", "-std=c++23", "-O2",
            "-Wall", "-Wextra", "-Werror", "-static-libstdc++", "-I", SDK / "include",
            ROOT / "tests/terrain_readback_android_test.cpp",
            SDK / "cmake/rexglue_host_alloc_stub.cpp", library, "-o", test,
        ], check=True)

        remote = "/data/local/tmp/terrain-" + uuid.uuid4().hex
        adb("shell", "mkdir", "-m", "700", remote)
        try:
            for file in (library, test):
                target = remote + "/" + file.name
                adb("push", file, target)
                expected = hashlib.sha256(file.read_bytes()).hexdigest()
                if adb("shell", "sha256sum", target).split()[0] != expected:
                    raise RuntimeError(f"Transfer failed for {file.name}")
            adb("shell", "chmod", "700", remote + "/verify")
            adb("shell", f"cd {remote} && LD_LIBRARY_PATH=. timeout 15 nice -n 10 ./verify",
                capture=False)
        finally:
            adb("shell", "rm", "-f", remote + "/verify", remote + "/librexbase.so")
            adb("shell", "rmdir", remote)


if __name__ == "__main__":
    main()
