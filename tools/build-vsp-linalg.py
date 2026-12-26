"""Extract the bundled MoeSR model once. Each backend is optional at build time."""
from pathlib import Path
import re, sys, hashlib, json, subprocess, struct
root = Path(__file__).resolve().parents[1]
assets = root/'assets/builtin-shaders'
out = Path(sys.argv[1]).resolve()
out.mkdir(parents=True, exist_ok=True)
dxc = Path(sys.argv[2]) if sys.argv[2]!='-' else None
data = bytearray()
header = []
def floats(s):
    return [float(t.strip(' f')) for t in s.split(',')]
def emit(vals, fmt='f'):
    data.extend(struct.pack('<'+str(len(vals))+fmt, *vals))
def constant(name, value):
    header.append(f'constexpr unsigned {name}={value};')
def package(name, model):
    src = assets/name
    blob = (assets/(name+'.vsrhlsl')).read_bytes()
    meta = json.loads((assets/(name+'.vsrhlsl.json')).read_bytes())
    if hashlib.sha256(src.read_bytes()).hexdigest()!=meta['sha256'] or hashlib.sha256(blob).hexdigest()!=meta['packageSha256']:
        raise ValueError(f'Shader or package hash mismatch: {name}')
    header.append(f'{{{len(blob)-12}, {model}, "'+hashlib.sha256(blob[12:]).hexdigest()+'"},')
    return src.read_text(encoding='utf-8')
header.append('constexpr struct { unsigned bytes, model; const char* hash; } packages[] = {')
moe = package('moesr-50k.hlsl',1)
header.append('};')
def vectors(s):
    return [floats(m) for m in re.findall(r'float4\(([^()]*)\)',s)]
blocks=moe.split('//!HOOK MAIN')[1:-1]
assert len(blocks)==51
for layer in range(7):
    # [tap][input][output], followed by FP32 biases and PReLU slopes.
    ni,no = (3 if layer==0 else 32),(16 if layer==6 else 32)
    weights,bias,slope = [0.]*(9*ni*no),[0.]*no,[0.]*no
    for j,p in enumerate(blocks[8*layer:8*layer+8]):
        assert f'//!SAVE L{layer}_{j}' in p
        bias[j*4:j*4+4] = vectors(p.split('v +=')[0])[0]
        if layer!=6:slope[j*4:j*4+4] = vectors(p.split('return max')[1])[0]
        lines=[l for l in p.splitlines() if l.startswith('v +=')]
        assert len(lines)==(72 if layer else 27)
        for l in lines:
            x,y=map(int,re.search(r'int2\((-?\d),(-?\d)\)',l).groups())
            k=int(re.search(r'L\d_(\d)_raw',l)[1])*4 if layer else 'xyz'.index(l[-3])
            for z,v in enumerate(vectors(l)):
                idx=((4+3*y+x)*ni+k+z)*no+4*j
                weights[idx:idx+4]=v
    constant('moe'+str(layer),len(data))
    emit(weights,'e' if layer else 'f')
    emit(bias+slope)
header.append('alignas(16) constexpr unsigned char weights[] = {')
for i in range(0,len(data),32):header.append(','.join(map(str,data[i:i+32]))+',')
header.append('};')
if len(sys.argv)>3:
    glslc = Path(sys.argv[3])
    shared=['#pragma once','namespace vsr::moe {',*header,'}']
    (out/'VspMoeWeights.h').write_text('\n'.join(shared))
    subprocess.run([sys.executable, root/'tools/build-vsp-moe11.py',out],check=True)
    subprocess.run([sys.executable,'-B',root/'tools/build-vsp-vulkan.py',out,glslc],check=True)
    spirv=[]
    for name,defines in [('head',['HEAD']),('body',['MATRIX','CHANNELS=32']),('last',['MATRIX','CHANNELS=16']),('tail',['TAIL'])]:
        path=out/('moe-'+name+'.spv')
        subprocess.run([glslc,'--target-env=vulkan1.3','-O',*['-D'+d for d in defines],
                        '-o',path,root/'src/render/VspMoe.comp'],check=True)
        blob=path.read_bytes()
        words=struct.unpack('<%dI'%(len(blob)//4),blob)
        spirv.append('constexpr uint32_t spv_'+name+'[] = {')
        for i in range(0,len(words),16):spirv.append(','.join(map(str,words[i:i+16]))+',')
        spirv.append('};')
    (out/'VspMoeSpv.h').write_text('\n'.join(spirv))
if not dxc:
    sys.exit(0)
for name,entry,channels in [('head','head',32),('body','conv',32),('last','conv',12),('shuffle','shuffle',32)]:
    subprocess.run([dxc,'-T','cs_6_10','-HV','2021','-enable-16bit-types','-O3','-E',entry,'-DCHANNELS='+str(channels),
                    '-Fo',out/(name+'.dxil'),'-Fh',out/(name+'.h'),'-Vn','cs_'+name,root/'src/render/VspLinAlg.hlsl'],check=True)
    header.append(f'#include "{name}.h"')
(out/'VspWeights.h').write_text('\n'.join(header))
