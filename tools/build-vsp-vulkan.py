"""Build the same fullscreen / integer-tap graphs used by the two-GPU benchmark."""
from pathlib import Path
import hashlib, struct, sys
root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root/'tests/performance/shader-bench'))
from graph import prepare

out, glslc = map(Path, sys.argv[1:3])
spv = out/'graphics'
spv.mkdir(parents=True, exist_ok=True)
assets = root/'assets/builtin-shaders'
private = root/'dist/VS-GUI-Full/shaders/OpenNGU-AA-Medium-BestMatch-2x-SDR.hlsl'
blobs = [bytearray(), bytearray()]
offsets = {}
def shader(file, external):
    key = (file,external)
    if key not in offsets:
        data = (spv/file).read_bytes()
        offsets[key] = len(blobs[external])//4,len(data)//4
        blobs[external].extend(data)
    return offsets[key]

tables, models, packages = [], [], []
for model,name in enumerate(['anime4k-a-fast','anime4k-1x','anime4k-mode-a','OpenNGU'],1):
    external = model==4
    path = private if external else assets/(name+'.hlsl')
    if external and not path.is_file(): continue
    if model!=1:
        files = [path.with_suffix('.glsl.vsrhlsl')]
        if external: files.append(path.with_suffix('.hlsl.vsrhlsl'))
        for package in files:
            if external and not package.exists(): continue
            data=package.read_bytes()
            count=struct.unpack_from('<I',data,8)[0]
            packages.append(f'{{{model},{count},{len(data)-12},"{hashlib.sha256(data[12:]).hexdigest()}"}}')
    for kind,scale in enumerate([1,1.5,2,3,4]):
        if model==2 and kind!=0 or external and kind not in (1,2): continue
        target=(int(1920*scale),int(1080*scale))
        file, n, shape = prepare(path,glslc,spv,point=True,graphics=True,target=target,dynamic=True)
        rows=file.read_text().splitlines()
        slots=int(rows[0].split()[0])
        if slots>32: raise ValueError(f"{name}: too many texture slots ({slots})")
        # 1/2/4 are integer multiples of the input, 0 is the viewport, 5 half of it.
        def size(pair):
            w,h=map(int,pair)
            def axis(p,n,t):
                if p==t and kind in (1,3):return 0
                if p*2==t and kind==3:return 5
                assert p%n==0 and 0<p//n<=4,(name,pair)
                return p//n
            return axis(w,1920,target[0])*10+axis(h,1080,target[1])
        sizes=[size(line.split()) for line in rows[1:slots+1]]
        passes=[]
        for row in rows[slots+1:]:
            code,slot,k,*inputs=row.split()
            src=size(inputs[-2:])
            assert int(k)==len(inputs)-2 and int(k)<=16
            offset,length=shader(code,external)
            passes.append(f'{{{offset},{length},{slot},{src},{k},{{{",".join(inputs[:-2])}}}}}')
        assert sizes[int(slot)]==size(shape)
        label=f'g{model}_{kind}'
        tables.append('constexpr Draw '+label+'[]={'+',\n'.join(passes)+'};')
        models.append(f'{{{model},{kind},"{name}",{{{",".join(map(str,sizes))}}},{label},{n},{slots}}}')
        print(label,name,slots,n,shape,sizes,flush=True)
vert=shader('triangle.spv',False)
data=struct.unpack('<%dI'%(len(blobs[0])//4),blobs[0])
with (out/'VspGraphics.h').open('w') as h:
    print('constexpr uint32_t graphicsCode[]={',file=h)
    for i in range(0,len(data),16):print(','.join(map(str,data[i:i+16]))+',',file=h)
    print('};',*tables,sep='\n',file=h)
    print('constexpr unsigned vertexStart=%d, vertexWords=%d;'%vert,file=h)
    print('constexpr Graph graphs[]={'+',\n'.join(models)+'};',file=h)
    print('constexpr Signature signatures[]={'+',\n'.join(packages)+'};',file=h)
    print('constexpr unsigned privateBytes=%d;'%len(blobs[1]),file=h)
    print('constexpr char privateHash[]="'+hashlib.sha256(blobs[1]).hexdigest()+'";',file=h)
if blobs[1]:
    (out/'OpenNGU-AA-Medium-BestMatch-2x-SDR.vsrvk').write_bytes(blobs[1])
