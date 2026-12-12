from pathlib import Path
import random,sys,statistics
root=Path(__file__).parent
sys.path.insert(0,str(root/'out/shader-test-deps'))
import moderngl,texture2ddecoder as dec
ctx=moderngl.create_standalone_context(require=430)
src=(root/'bc3_astc.comp').read_text().split('void main()')[0]
cs=ctx.compute_shader(src+"""
layout(std430,binding=0) buffer Blocks { uvec4 data[]; };
void main(){uint i=gl_GlobalInvocationID.x; data[i]=encodeBlock(data[i]);}
""")
n=16384
data=random.Random(5).randbytes(16*n)
buf=ctx.buffer(data)
buf.bind_to_storage_buffer(0)
cs.run(n)
out=buf.read()
from PIL import Image
a=Image.frombytes('RGBA',(n*4,4),data,'bcn',3).tobytes('raw','BGRA')
b=dec.decode_astc(out,n*4,4,4,4)
for c in range(4):
 e=sorted(abs(i-j) for i,j in zip(a[c::4],b[c::4]))
 print(c,statistics.mean(e),e[int(len(e)*.99)],max(e))
 assert max(e)<=(43 if c==3 else 8), (c,max(e))
