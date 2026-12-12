from pathlib import Path
import sys, re, subprocess, zipfile
from build_paths import ROOT as root, OUT as out, game_files, game_folders, llvm_home

tools = llvm_home() / 'bin'
folders = game_folders(game_files())
variant = sys.argv[1] if len(sys.argv)>1 else '4k'
if variant not in ('4k','16k'): raise SystemExit('Use 4k or 16k')
suffix = '-16k' if variant=='16k' else ''
libs = root / ('rexglue-sdk-source/out/linux-arm64'+suffix)
thin = '--thin' in sys.argv[2:]
thin_libs = root / ('android-arm64-api33'+suffix) / 'thin'
if thin: suffix += '-thin'
components = """SDL3 main nfs_the_run_Engine_BuildInfo nfs_the_run_NFS_Main nfs_the_run_NFS_Splash
rexapp rexapu rexapu-sdl3 rexbase rexfilesystem rexgpu rexgpu-xenos-vulkan rexhid rexhid-sdl3
rexkernel rexppc rexui rexui-sdl3 rexxam rexxbdm""".split()
names = {'lib'+x+'.so' for x in components}
system = {'lib'+x+'.so' for x in 'android c dl log m z OpenSLES EGL GLESv2 GLESv3 vulkan jnigraphics mediandk aaudio'.split()}
def check(path):
    report = subprocess.check_output([tools/'llvm-readelf.exe','-h','-d',path],text=True)
    if not re.search(r'Machine:\s+AArch64',report): raise ValueError(f'Wrong architecture: {path}')
    needed = set(re.findall(r'NEEDED.*?\[([^]]+)\]',report))
    missing = needed - names - system
    if missing: raise ValueError(f'{path.name} needs {missing}')
    if path.name.startswith('libnfs_the_run') or path.name=='libmain.so':
        exports = subprocess.check_output([tools/'llvm-nm.exe','-D','--defined-only',path],text=True)
        symbol = 'SDL_main' if path.name=='libmain.so' else 'ReXGetModuleImage'
        if not re.search(r'\b'+symbol+r'$',exports,re.M): raise ValueError(f'{path.name} missing {symbol}')
stage = out/('arm64-v8a'+suffix)
stage.mkdir(parents=True,exist_ok=True)
missing=[]
for name in sorted(names):
    src = (thin_libs if thin and name == 'libnfs_the_run_NFS_Main.so' else libs)/name
    if not src.is_file():
        missing.append(name)
        continue
    dest = stage/name
    if not dest.exists() or dest.stat().st_mtime < src.stat().st_mtime:
        subprocess.run([tools/'llvm-strip.exe','--strip-unneeded','-o',dest,src],check=True)
    check(dest)
print(f'Validated {len(names)-len(missing)}/{len(names)} ARM64 libraries')
if missing: raise SystemExit('Awaiting: '+', '.join(missing))
subprocess.run([sys.executable, root/'android-game/check-imports.py', suffix], check=True)
with zipfile.ZipFile(out/'base.apk') as base, zipfile.ZipFile(out/('unsigned'+suffix+'.apk'),'w',zipfile.ZIP_DEFLATED,compresslevel=3) as apk:
    for item in base.infolist(): apk.writestr(item,base.read(item))
    apk.writestr('assets/game-folders.txt','\n'.join(folders))
    shader_seed = out/'shader-seed'
    seed_names = ('4541094A.xsh', '4541094A.fbo.vk.xpso')
    if all((shader_seed/name).is_file() for name in seed_names):
        for name in seed_names:
            apk.write(shader_seed/name, 'assets/shader-seed/'+name)
    apk.write(out/'dex/classes.dex','classes.dex')
    for name in sorted(names): apk.write(stage/name,'lib/arm64-v8a/'+name)

