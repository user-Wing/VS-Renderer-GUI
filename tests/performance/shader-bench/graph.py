"""Compile the VSP HLSL subset for a fixed input and target. No shaders are bundled."""
from pathlib import Path
import re
import struct
import subprocess
import operator
from hashlib import sha256

def evaluate(expr, sizes):
    binary = {"+": operator.add, "*": operator.mul, "-": operator.sub, "/": operator.truediv,
              "<": operator.lt, ">": operator.gt, "=": operator.eq}
    stack = []
    for token in expr.split():
        if token == "!":
            stack[-1] = not stack[-1]
        elif token in binary:
            b, a = stack.pop(), stack.pop()
            stack.append(binary[token](a, b))
        elif token.endswith((".w", ".h")):
            stack.append(sizes[token[:-2]][token[-1] == "h"])
        else:
            stack.append(float(token))
    if len(stack) != 1:
        raise ValueError(expr)
    return stack[0]

def vector_convolution(source):
    def expand(match):
        value, weights = match.groups()
        return "float4(product(half4("+value+"), "+weights.replace("float4(","half4(").replace("0.0f.xxxx","half4(0,0,0,0)")+"));"
    return """half4 product(half4 a,half4 x,half4 y,half4 z,half4 w) {
    return (a.xxxx*x + a.yyyy*y) + (a.zzzz*z + a.wwww*w);
}
"""+re.sub(r"mul\((.*), float4x4\((.*?)\)\);", expand, source)

def kernel(source, src, dst, block, point, graphics):
    # VSP supplies the same linear clamp sampler in every slot.
    source = re.sub(r"register\(s\d+\)", "register(s16)", source)
    source = source.replace("cbuffer Sizes:register(b0){float4 sourceSize;float4 outputSize;};",
        f"static const float4 sourceSize=float4({src[0]},{src[1]},1.0/{src[0]},1.0/{src[1]});\n"
        f"static const float4 outputSize=float4({dst[0]},{dst[1]},1.0/{dst[0]},1.0/{dst[1]});")
    source = re.sub(r"\bmain\(", "pixel(", source)
    if "SPIRV_Cross_Input" in source:
        call = "SPIRV_Cross_Input stage; stage.uv=coord; outTex[tid.xy]=pixel(stage).outColor;"
        if point:
            # Only same-size taps at integer offsets can bypass linear filtering.
            source = re.sub(r"(\w+_raw)\.SampleLevel\(\w+, uv, 0.0f\)", r"\1.Load(int3(pixelId,0))", source)
            source = re.sub(r"(\w+_raw)\.SampleLevel\(\w+, uv \+ \((.*?) \* \(1\.0f\.xx / float2\(int2\(spvTextureSize\(\1, uint\(0\), \w+\)\)\)\)\), 0\.0f\)",
                rf"\1.Load(int3(clamp(pixelId+int2(\2),int2(0,0),int2({dst[0]-1},{dst[1]-1})),0))", source)
    else:
        call = "outTex[tid.xy]=pixel(coord,float4(float2(tid.xy)+0.5,0,1));"
    source = "static int2 pixelId;\n"+source
    if graphics:
        call = call.replace("outTex[tid.xy]=", "return ")
        return source+f"""
float4 main(float4 position:SV_Position):SV_Target {{
    uint3 tid=uint3(position.xy,0);
    pixelId=int2(tid.xy);
    float2 coord=position.xy/float2({dst[0]},{dst[1]});
    {call}
}}
"""
    return source+f"""
RWTexture2D<float4> outTex : register(u17);
[numthreads({block},8,1)] void main(uint3 tid : SV_DispatchThreadID){{
    if (tid.x>={dst[0]} || tid.y>={dst[1]}) return;
    pixelId=int2(tid.xy);
    float2 coord=(float2(tid.xy)+0.5)/float2({dst[0]},{dst[1]});
    {call}
}}
"""

def compile_kernel(glslc, text, file, stage):
    p = subprocess.run([glslc, "-x", "hlsl", f"-fshader-stage={stage}", "-O", "-fhlsl-16bit-types",
                        "--target-env=vulkan1.1", "-", "-o", "-"],
                       input=text.encode(), capture_output=True)
    if p.returncode:
        raise ValueError(p.stderr.decode(errors="replace"))
    if stage!="compute":
        file.write_bytes(p.stdout)
        return
    # glslc maps RWTexture2D<float4> to Rgba32f. The view is R16G16B16A16_SFLOAT.
    words = list(struct.unpack(f"<{len(p.stdout)//4}I", p.stdout))
    i, changed = 5, 0
    while i < len(words):
        size, op = words[i] >> 16, words[i] & 65535
        if op == 25 and words[i+7:i+9] == [2, 1]:  # OpTypeImage, storage, Rgba32f
            words[i+8] = 2  # Rgba16f
            changed += 1
        if not size:
            raise ValueError("Invalid SPIR-V instruction")
        i += size
    if changed != 1:
        raise ValueError("Unexpected storage image declaration")
    file.write_bytes(struct.pack(f"<{len(words)}I", *words))

def prepare(shader, glslc, folder, block=8, point=False, mixed=False, graphics=False,
            target=(3840,2160), dynamic=False):
    if graphics and not (folder/"triangle.spv").exists():
        compile_kernel(glslc, """float4 main(uint id:SV_VertexID):SV_Position{
            return float4(id==1 ? 3 : -1,id==2 ? 3 : -1,0,1);
        }""",folder/"triangle.spv","vertex")
    text = shader.read_text(encoding="utf-8-sig")
    sizes = {"NATIVE":(1920,1080), "OUTPUT":target, "MAIN":(1920,1080)}
    names = {"MAIN":0}
    graph, shapes = [], [sizes["NATIVE"]]
    for body in sorted(text.split("//!HOOK ")[1:], key=lambda b: b.startswith("PREKERNEL")):
        hook, code = body.split("\n",1)
        if hook not in ("MAIN","PREKERNEL"):
            raise ValueError(hook)
        if hook not in names:
            names[hook],sizes[hook] = names["MAIN"],sizes["MAIN"]
        names["HOOKED"], sizes["HOOKED"] = names[hook], sizes[hook]
        info = re.findall(r"^//!(\w+) (.+)$", code, re.M)
        meta = dict(info)
        if not evaluate(meta.get("WHEN","1"), sizes):
            continue
        dst = tuple(round(evaluate(meta.get(k,"HOOKED."+d), sizes)) for k,d in (("WIDTH","w"),("HEIGHT","h")))
        inputs = [names[v] for k,v in info if k == "BIND" and v!="NATIVE"]
        same = all(shapes[k] == dst for k in inputs)
        source = kernel(code, sizes["HOOKED"], dst, block, point and same, graphics)
        if dynamic:
            # Bake the graph topology, but supply actual viewport sizes per draw.
            source = re.sub(r"static const float4 (sourceSize|outputSize)=float4\(.*?\);", "", source)
            source = source.replace(f"position.xy/float2({dst[0]},{dst[1]})", "position.xy*outputSize.zw")
            source = source.replace(f"int2({dst[0]-1},{dst[1]-1})", "(int2(outputSize.xy)-1)")
            source = "[[vk::push_constant]] cbuffer Sizes { float4 sourceSize; float4 outputSize; };\n" + source
        if mixed and same and "float4x4(" in source and "mul(max(" in source:
            source = vector_convolution(source)
        spirv = sha256(source.encode()).hexdigest()+".spv"
        if not (folder/spirv).exists():
            compile_kernel(glslc, source, folder/spirv,"fragment" if graphics else "compute")
        save = meta.get("SAVE",hook)
        shapes.append(dst)
        graph.append((spirv, inputs, sizes["HOOKED"]))
        names[save],sizes[save] = len(graph),dst
    if not graph or names.get("PREKERNEL",names["MAIN"]) != len(graph):
        raise ValueError("Expected final output")
    # Retire a surface after its last use, except the fixed resident input.
    last = [0]*len(shapes)
    for i,(_,inputs,_) in enumerate(graph,1):
        for j in inputs:
            last[j] = i
    owner, slots, passes = [0],[0],[]
    for i,(spirv,inputs,src) in enumerate(graph,1):
        slot = next((s for s,j in enumerate(owner) if s and last[j]<i and shapes[j]==shapes[i]),len(owner))
        if slot == len(owner):
            owner.append(i)
        owner[slot] = i
        slots.append(slot)
        passes.append((spirv,slot,len(inputs),*(slots[j] for j in inputs),*(src if dynamic else ())))
    plan = folder/"graph.txt"
    with plan.open("w",encoding="ascii") as f:
        print(len(owner), len(graph),block,int(graphics),int(mixed),file=f)
        for j in owner:
            print(*shapes[j],file=f)
        for row in passes:
            print(*row,file=f)
    return plan,len(graph),shapes[-1]
