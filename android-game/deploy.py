"""Check the local disc tree, or install a debug APK and sync the selected files."""
import argparse
import shlex
import subprocess
import time

from build_paths import OUT, game_files, game_folders, sdk_home

PACKAGE = 'local.nfs.run'
TARGET = f'/sdcard/Android/data/{PACKAGE}/files/game'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--install', action='store_true', help='Install, transfer data, and launch')
    parser.add_argument('--serial', help='Target from adb devices. Required for --install.')
    parser.add_argument('--thin', action='store_true', help='Use the ThinLTO build')
    args = parser.parse_args()
    if args.install and not args.serial:
        parser.error('--install requires --serial')
    files = game_files()
    sizes = {name: path.stat().st_size for name, path in files.items()}
    total = sum(sizes.values())
    print(f'{len(files)} game files, {total:,} bytes.', flush=True)
    if not args.install:
        return

    adb = sdk_home() / 'platform-tools/adb.exe'
    device = [adb, '-s', args.serial]

    def run(*command, capture=False):
        return subprocess.run([*device, *command], check=True, text=True,
                              stdout=subprocess.PIPE if capture else None).stdout

    def shell(*command):
        return run('shell', shlex.join(command), capture=True).strip()

    devices = subprocess.check_output([adb, 'devices'], text=True).splitlines()
    if not any(row.split() == [args.serial, 'device'] for row in devices):
        raise SystemExit('Selected device is disconnected or unauthorized.')
    if 'arm64-v8a' not in shell('getprop', 'ro.product.cpu.abilist') or int(shell('getprop', 'ro.build.version.sdk')) < 33:
        raise SystemExit('Requires ARM64 Android API 33 or newer')
    page = int(shell('getconf', 'PAGESIZE'))
    if page not in (4096, 16384):
        raise SystemExit(f'Unsupported system page size {page}')
    suffix = '-16k' if page == 16384 else ''
    if args.thin:
        suffix += '-thin'
    apk = OUT / f'TheRun-arm64{suffix}-debug.apk'
    if not apk.is_file():
        raise SystemExit(f'Missing {apk}')
    free = int(shell('df', '-k', '/data').splitlines()[-1].split()[3]) * 1024
    if free < total + 512 * 1024**2:
        raise SystemExit('Insufficient free space')
    print(f'Page size {page}. Installing {apk.name}.', flush=True)
    run('install', '-r', apk)
    activity = PACKAGE + '/.RunActivity'
    owner = shell('pm', 'list', 'packages', '-U', PACKAGE).split('uid:')[1].strip()
    if not owner.isdigit():
        raise SystemExit('Cannot determine app UID')
    directory_check = ' && '.join(
        f'test "$(stat -c %u {shlex.quote(TARGET + "/" + folder)} 2>/dev/null)" = {owner}'
        for folder in ['.', *game_folders(files)]
    )

    def directories_ready():
        return subprocess.run([*device, 'shell', directory_check], check=False).returncode == 0

    if not directories_ready():
        run('shell', 'am', 'start', '-W', '-n', activity)
        for _ in range(30):
            if directories_ready():
                break
            time.sleep(1)
        else:
            raise SystemExit('Unlock the device and open The Run to create its game folders.')
    shell('am', 'force-stop', PACKAGE)
    for name, path in sorted(files.items()):
        dest = TARGET + '/' + name
        run('push', '--sync', path, dest)
        if int(shell('stat', '-c', '%s', dest)) != sizes[name]:
            raise SystemExit('Size mismatch: ' + name)
    print('All game file sizes verified. Launching The Run.', flush=True)
    run('shell', 'am', 'start', '-W', '-n', activity)


if __name__ == '__main__':
    main()
