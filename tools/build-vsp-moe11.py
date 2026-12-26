"""Compile the Shader Model 5 fallback offline with the Windows SDK."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

source = Path(__file__).resolve().parents[1] / "src/render/VspMoe11.hlsl"
out = Path(sys.argv[1])
out.mkdir(parents=True, exist_ok=True)
fxc = shutil.which("fxc")
if not fxc:
    kits = Path(os.environ["ProgramFiles(x86)"]) / "Windows Kits/10/bin"
    fxc = max(kits.glob("10.*/x64/fxc.exe"))
header = ["#pragma once", "namespace vsr::moe11 {"]
with tempfile.TemporaryDirectory() as tmp:
    blob = Path(tmp) / "shader.dxbc"
    for name, cin, groups, targets in [
        ("vs", 0, 0, 0), ("head", 3, 8, 8), ("body", 32, 8, 8),
        ("tail", 32, 4, 3), ("shuffle", 0, 0, 0),
        ("nv_head", 3, 8, 8), ("nv_body", 32, 2, 2), ("nv_tail", 32, 4, 3)
    ]:
        cmd = [fxc, "/nologo", "/Qstrip_reflect", "/Qstrip_debug", "/O3", "/Fo", blob,
               "/T", "vs_5_0" if name == "vs" else "ps_5_0", "/E", "conv" if cin else name]
        if name.startswith("nv_"):
            cmd.append("/DSTATIC_TAPS=1")
        if cin:
            cmd += [f"/DCIN={cin}", f"/DGROUPS={groups}", f"/DTARGETS={targets}"]
        subprocess.run([*cmd, source], check=True)
        data = blob.read_bytes()
        header.append(f"inline constexpr unsigned char dxbc_{name}[] = {{")
        for i in range(0, len(data), 32):
            header.append(",".join(map(str, data[i:i+32])) + ",")
        header.append("};")
header.append("}")
(out / "VspMoe11Dxbc.h").write_text("\n".join(header), encoding="ascii")
