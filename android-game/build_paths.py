"""Paths shared by the Windows build, APK packager and device installer."""
import os
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / 'android-game/out'
ASSETS = ROOT / 'pc/assets'


def sdk_home():
    if not os.environ.get('ANDROID_HOME'):
        raise SystemExit('Set ANDROID_HOME to the Android SDK directory.')
    return Path(os.environ['ANDROID_HOME'])


def llvm_home():
    ndk = os.environ.get('ANDROID_NDK_HOME')
    ndk = Path(ndk) if ndk else sdk_home() / 'ndk/29.0.14206865'
    return ndk / 'toolchains/llvm/prebuilt/windows-x86_64'


def game_files(assets=ASSETS):
    """Map app-relative names to files in the local, extracted disc."""
    files = {name: assets / name for name in (
        'Default.xex', 'Engine.BuildInfo.xex', 'NFS.Main.xex', 'NFS.Splash.xex', 'NxeArt'
    )}
    # The Android game root is case-sensitive. Only the logo movie is used.
    files['movies/logos.wmv'] = assets / 'Movies/LOGOS.wmv'
    for folder in ('Data', 'Scripts'):
        directory = assets / folder
        if not directory.is_dir():
            raise SystemExit(f'Missing directory {directory}')
        for path in directory.rglob('*'):
            if path.is_file():
                files[path.relative_to(assets).as_posix()] = path
    for name, path in files.items():
        if not path.is_file() or not path.stat().st_size:
            raise SystemExit(f'Missing or empty game file {path}')
    if not any(name.endswith('Level_0100_SanFrancisco.sb') for name in files):
        raise SystemExit('Missing San Francisco level in pc/assets/Data')
    return files


def game_folders(files):
    return sorted({parent.as_posix() for name in files for parent in Path(name).parents
                   if parent != Path('.')})
