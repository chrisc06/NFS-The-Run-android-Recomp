import re,sys,collections,statistics
from pathlib import Path
samples=[]
for part in Path(sys.argv[1]).read_text(errors='replace').split('VK PASSES count=')[1:]:
    rows=re.findall(r'VK PASS (\d+) (\d+x\d+ c\d+ d\d+) draws=(\d+) us=(\d+)',part)
    if len(rows)!=int(part.split()[0]): continue
    samples.append(rows)
for rows in sorted(samples,key=lambda rows:sum(int(r[2]) for r in rows),reverse=True)[:3]:
    groups=collections.defaultdict(list)
    for i,area,draws,us in rows:
        groups[area].append(int(us))
    print(len(rows),'passes',sum(int(r[2]) for r in rows),'draws',sum(int(r[3]) for r in rows)/1000,'ms')
    print([(a,len(t),round(sum(t)/1000,2)) for a,t in sorted(groups.items(),key=lambda g:-sum(g[1]))[:5]])
    print(sorted(rows,key=lambda r:-int(r[3]))[:3])
