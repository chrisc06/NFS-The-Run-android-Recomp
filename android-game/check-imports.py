"""Check ARM64 imports against each module's dependencies and API 33 stubs."""
import subprocess,sys,re
from pathlib import Path
from build_paths import llvm_home

ndk=llvm_home()
stubs=ndk/'sysroot/usr/lib/aarch64-linux-android/33'
stage=Path(__file__).parent/'out'/('arm64-v8a'+(sys.argv[1] if len(sys.argv)>1 else ''))
deps={}
exports={}
imports={}
def inspect(p):
    if p.name in deps:return
    dyn=subprocess.check_output([ndk/'bin/llvm-readelf.exe','-d',p],text=True)
    deps[p.name]=set(re.findall(r'NEEDED.*?\[([^]]+)\]',dyn))
    exports[p.name]=set()
    imports[p.name]=set()
    for line in subprocess.check_output([ndk/'bin/llvm-nm.exe','-D','-P',p],text=True).splitlines():
        name,kind,*_=line.split()
        name=name.split('@')[0]
        if kind=='U':imports[p.name].add(name)
        elif kind not in ('w','v'):exports[p.name].add(name)
    for name in deps[p.name]:
        inspect(stage/name if (stage/name).exists() else stubs/name)
libs=list(stage.glob('*.so'))
assert len(libs)==20
failed=False
for p in libs:
    inspect(p)
    pending={p.name}
    seen=set()
    missing=imports[p.name].copy()
    while pending:
        lib=pending.pop()
        seen.add(lib)
        missing-=exports[lib]
        pending.update(deps[lib]-seen)
    if missing:
        print(p.name,len(missing),sorted(missing)[:3])
        failed=True
print(len(libs),'libraries checked')
sys.exit(int(failed))

