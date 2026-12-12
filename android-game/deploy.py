"""Install the local test build and matching game tree on the Find X10 only."""
from pathlib import Path
import argparse, shlex, subprocess, time
root = Path(__file__).resolve().parent.parent
adb = Path('E:/ASDK/platform-tools/adb.exe')
serial = '3B169Q00FZZ00000'
package = 'local.nfs.run'
target = f'/sdcard/Android/data/{package}/files/game'
apk = root/'android-game/out/TheRun-arm64-debug.apk'
game = root/'pc/movie-control-logos'
def run(*args, capture=False):
    return subprocess.run([adb, '-s', serial, *args], check=True, text=True,
                          stdout=subprocess.PIPE if capture else None).stdout
def shell(*args):
    return run('shell', shlex.join(args), capture=True).strip()
def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--install', action='store_true')
    args = parser.parse_args()
    files = [x for x in game.iterdir() if x.is_file()]
    for folder in ('Data', 'Scripts', 'movies'):
        files.extend(x for x in (game/folder).rglob('*') if x.is_file())
    manifest = {f.relative_to(game).as_posix():f.stat().st_size for f in files}
    for name in ['Default.xex','NFS.Main.xex','NFS.Splash.xex','Engine.BuildInfo.xex','movies/logos.wmv']:
        if not manifest.get(name): raise SystemExit(f'Missing {name}')
    if not any(k.endswith('Level_0100_SanFrancisco.sb') for k in manifest):
        raise SystemExit('Missing San Francisco level')
    total = sum(manifest.values())
    print(f'{len(files)} game files, {total:,} bytes. APK {apk.stat().st_size:,} bytes.',flush=True)
    if not args.install: return
    devices = subprocess.check_output([adb,'devices'],text=True).splitlines()
    if not any(row.split()==[serial,'device'] for row in devices):
        raise SystemExit('Find X10 is not connected and authorized over USB.')
    if shell('getprop','ro.serialno') != serial: raise SystemExit('Unexpected device serial')
    if 'arm64-v8a' not in shell('getprop','ro.product.cpu.abilist') or int(shell('getprop','ro.build.version.sdk'))<33:
        raise SystemExit('Requires ARM64 Android API 33 or newer')
    page = int(shell('getconf','PAGESIZE'))
    if page not in (4096,16384): raise SystemExit(f'Unsupported system page size {page}')
    selected = apk if page == 4096 else apk.with_name('TheRun-arm64-16k-debug.apk')
    if not selected.is_file(): raise SystemExit(f'Missing {selected}')
    print(f'Page size {page}. Installing {selected.name}.',flush=True)
    free = int(shell('df','-k','/data').splitlines()[-1].split()[3])*1024
    if free < total+512*1024**2: raise SystemExit('Insufficient free space')
    run('install','-r',selected)
    activity = package+'/.RunActivity'
    owner = shell('pm','list','packages','-U',package).split('uid:')[1].strip()
    folders = sorted({Path(key).parent.as_posix() for key in manifest})
    directory_check = ' && '.join(
        f'test "$(stat -c %u {shlex.quote(target+"/"+folder)} 2>/dev/null)" = {owner}'
        for folder in folders
    )
    def directories_ready():
        return subprocess.run([adb, '-s', serial, 'shell', directory_check],
                              check=False).returncode == 0
    if not directories_ready():
        run('shell','am','start','-W','-n',activity)
        for _ in range(30):
            if directories_ready():
                break
            time.sleep(1)
        else:
            raise SystemExit('Game folders must be created by the app. Unlock the Find X10 and open The Run.')
    shell('am','force-stop',package)
    for name, size in sorted(manifest.items()):
        dest = target+'/'+name
        run('push','--sync',game/name,dest)
        if int(shell('stat','-c','%s',dest)) != size: raise SystemExit('Size mismatch: '+name)
    print('All game file sizes verified. Launching The Run.',flush=True)
    run('shell','am','start','-W','-n',package+'/.RunActivity')
if __name__ == '__main__': main()
