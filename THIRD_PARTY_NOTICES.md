# 第三方组件声明

本项目源码采用 MIT License。正式 Windows 包还包含以下独立第三方组件；它们分别遵循各自许可证，本项目许可证不会取代其条款。

| 组件 | 用途 | 来源 / 许可证 |
| --- | --- | --- |
| Qt 6.10.2 | GUI 与 Win32 平台插件 | [Qt](https://www.qt.io/)；LGPL-3.0/GPL-3.0/商业多重许可 |
| VapourSynth R83 RC1 | VPY 执行与逐帧处理 | [VapourSynth](https://github.com/vapoursynth/vapoursynth)；LGPL-2.1 |
| Neo f3kdb r10、[xClean 去色带预设](https://github.com/mysteryx93/xClean)、CAMBI 1.2.0、NRDB dd2f56a | 去色带与评分 | [Neo f3kdb](https://github.com/HomeOfAviSynthPlusEvolution/neo_f3kdb)、[CAMBI](https://github.com/sgt0/vapoursynth-cambi)、[NRDB](https://github.com/dubhatervapoursynth/vapoursynth-nrdb) |
| VS‑Jetpack 2.2.0、Akarin、Resize2、EdgeMasks 与 Python 依赖 | 去色带与细节蒙版 | [VS‑Jetpack](https://github.com/Jaded-Encoding-Thaumaturgy/vs-jetpack)，包元数据与许可见内置 Python 的 site-packages |
| Python Embedded | VapourSynth Python 环境 | [Python](https://www.python.org/)；PSF License |
| FFF Project / 3FP | 左右视频呈现 | [FFF Project](https://github.com/Lake1059/FFF_Project)；MIT |
| FFmpeg shared libraries | 3FP 解码依赖 | [FFmpeg](https://ffmpeg.org/)；以发布包所含构建的配置为准，通常为 LGPL/GPL |
| L-SMASH Works、FFMS2 | VapourSynth 源滤镜 | 通过 VSRepo 获取；许可证及源码链接见各 VSRepo 包元数据 |
| fmtconv、RemoveGrain、AddGrain、VSZip、nlm-ispc、CAS、Zsmooth、Deblock、ZNEDI3、EEDI3、SangNom、Bwdif、VIVTC | VapourSynth 处理插件 | 通过 PyPI/VSRepo 获取；许可证及源码链接见各项目包元数据 |
| vs-placebo 2.0.4 / libplacebo | VapourSynth 中执行 Anime4K 等 mpv GLSL | [vs-placebo](https://github.com/Lypheo/vs-placebo)、[libplacebo](https://github.com/haasn/libplacebo)；LGPL-2.1+ |
| vsrplacebo 平面 Shader | 减少着色器串联的回读与拆包 | 基于 vs-placebo `06389c9a41abaf668ee2e469dd562231a8af297d`；LGPL-2.1+；修改源码与许可在 `third_party/vsr-placebo`，本地 Full 同附 `licenses/vsr-placebo-source` |
| AWJimage 1.3.1 | 独立原生图片压缩转换CLI | [AWJimage](https://github.com/Dominic485649/AWJimage/releases/tag/1.3.1)；AGPL-3.0，随包保留许可证、完整上游NOTICE和固定修订对应源码；不链接进本项目 |

发布包内同时保留 Qt、Python、VapourSynth 等组件随附的许可证文件。重新分发前请核对你所替换的 FFmpeg 和 VapourSynth 插件构建配置。

Full发行打包会剥离无签名原生模块的非运行符号，并移除Agent依赖的类型声明与源码映射；不修改运行代码及导出接口，签名和托管程序不参与符号剥离。AWJ独立CLI与MKV工具使用7z归档按需展开；AWJ保留1.3.1对应源码与完整上游法律文件，移除旧版1.2.1源码残留。

## Microsoft Edge WebView2

论坛社区按需使用 Windows 的 Evergreen Runtime。构建采用 Microsoft.Web.WebView2 1.0.3719.77，随 Renderer 复制 x64 加载器和 `WebView2-LICENSE.txt`。 [WebView2 SDK](https://www.nuget.org/packages/Microsoft.Web.WebView2/1.0.3719.77)

论坛阅读和预览离线使用 Lute（取自源站锁定的 Vditor 3.11.3 构建，木兰宽松许可证第 2 版）、KaTeX 0.19.1（MIT，随附 WOFF2 字体）和 DOMPurify 3.4.18（采用 MPL 2.0）。许可随 `community-markdown/vendor/` 分发。 [Lute](https://github.com/88250/lute) [KaTeX](https://github.com/KaTeX/KaTeX/tree/v0.19.1) [DOMPurify](https://github.com/cure53/DOMPurify/tree/3.4.18)

论坛编辑器随附 Vditor 3.11.3，许可见 `community-markdown/vendor/vditor/LICENSE`。 [Vditor](https://github.com/Vanessa219/vditor)

代码语法高亮使用 Highlight.js 11.12.0（BSD-3-Clause）。PDF 预览使用 PDF.js 6.5.438（Apache-2.0，随附 CMap 与标准字体及各自许可）。 [Highlight.js](https://www.npmjs.com/package/@highlightjs/cdn-assets/v/11.12.0) [PDF.js](https://github.com/mozilla/pdf.js/tree/v6.5.438)

## Agent 的 Node / npm / MCP 运行时

`runtime/agent/` 使用独立进程提供 MCP stdio 与 Streamable HTTP 连接，不改变 Qt/C++ 模块的许可。Node.js v24.19.0 x64 来自本机既有 Node 安装（MIT，内含组件另见完整声明），npm 11.17.0 为 Artistic-2.0，官方 `@modelcontextprotocol/client` / `@modelcontextprotocol/core` 2.4.0 为 Apache-2.0。对应来源为 [Node.js](https://github.com/nodejs/node/tree/v24.19.0)、[npm CLI](https://github.com/npm/cli/tree/v11.17.0)、[MCP TypeScript SDK](https://github.com/modelcontextprotocol/typescript-sdk)。

`tools/agent-runtime/package-lock.json` 固定 npm 版本及下载完整性；`tools/stage-agent-runtime.ps1` 只安装生产依赖并禁用安装脚本。Node/npm 的完整声明及各依赖法律文件随运行时保留，157 个包实例的具体版本、许可、文件路径与补齐来源见 `runtime/agent/components.json`，简表见 `COMPONENTS.md`。少数 npm 包未自带独立法律文件时，保留其元数据及精确源提交来源，并附有明确标注的标准许可参考，不虚构版权声明。开发测试服务器与 fixtures 不进入运行时。

Agent 的指令、技能与队列设计参考 [DeepSeek Harness](https://github.com/deepseek-ai/deepseek-harness/tree/fcc0ad462172522aaf5c93a7b2e01f6b9f0b0159)；该仓库仅作为研究参考，未将其 monorepo 或依赖作为本产品运行时分发。

## 可选 D3D11 色彩运行时

`color/` 使用 MSYS2 UCRT64 二进制包的 libplacebo 7.360.1-2（LGPL-2.1+）、LittleCMS 2.19.1（MIT）及其 shaderc / glslang / SPIRV-Cross / SPIRV-Tools / libdovi / MinGW runtime 等依赖。完整包 URL、版本和 SHA-256 在 `third_party/color/packages.json`，实际部署 DLL 闭包与原始 / 修改后哈希在 `color/runtime.json`；许可证保留于 `color/licenses/`。

源码可从 [libplacebo](https://github.com/haasn/libplacebo/tree/v7.360.1)、[LittleCMS](https://github.com/mm2/Little-CMS)、[MSYS2 包工程](https://github.com/msys2/MINGW-packages) 获取，其他包来源见各固定包的 MSYS2 元数据。为避免与 Qt / VS 的 GCC runtime 冲突，仅修改 PE 导入名和部署文件名为 `v3_` 前缀，不修改可执行代码。第三方 DLL 动态链接并保持可替换，不改变其独立许可证；重新分发者应保留修改说明与对应源码获取路径。


## GLSL / HLSL 导入工具

`runtime/shader-tools/` 携带 MSYS2 UCRT64 的 `glslc`、SPIRV-Cross 及其配套 GCC / winpthreads 运行库，用于首次导入 GLSL 时生成 HLSL。包版本、来源与 SHA-256 沿用 `third_party/color/packages.json`，随工具复制为 `packages.json`；原始许可证保留于同目录 `licenses/`。这些工具以独立进程运行，未修改其可执行代码，运行库留在工具目录中。HLSL / 缓存字节码执行使用 Windows D3D11 / D3DCompiler，不依赖 Python、VapourSynth 或 Windows SDK。

## Super-XBR 单阶段色度 / 放大核

Hyllian, Copyright (c) 2015. MIT License. Adapted from the pass-0 diagonal kernel in [MPDN Extensions](https://github.com/zachsaw/MPDN_Extensions/blob/master/Extensions/RenderScripts/Super-xBR/super-xbr.hlsl). The original source and full license are retained in `third_party/shaders/super-xbr-upstream.hlsl` and deployed under `shader-licenses`. This implementation is the single-stage variant, not the complete three-pass scaler.


- RIFE Vulkan：styler00dollar/VapourSynth-RIFE-ncnn-Vulkan r9_mod_v33，MIT；基于 Practical-RIFE 与 Tencent NCNN，对应 MIT/BSD 声明附在 `rife-licenses`。两套转换模型来自用户已安装的 VideoEnhancer RIFE 目录，精确哈希记录于 third_party/rife/runtime-sha256.json。以 NCNN param/bin 形式部署，不包含 PyTorch PKL 或 CUDA/TensorRT。
- MVTools v29：dubhatervapoursynth/vapoursynth-mvtools，GPL-2.0；通过 `vapoursynth-mvtools==29` Windows API 4 wheel 部署，完整许可随运行时 `MVTools-LICENSE.txt` 提供；源码见 https://github.com/dubhatervapoursynth/vapoursynth-mvtools/tree/17250aa979616ac48dfb0e18abfdcf2bd4e3afc0 。
- Descale r11：Irrational-Encoding-Wizardry/descale，MIT；来源与使用参数见 README 和依赖说明。

## 1.0.2 本机便携资源

- `shaders/*.glsl`：从本机 FFmpegFreeUI libplacebo 目录复制的 Anime4K 系列文件，保留文件内上游版权与许可。来源为用户现有资源，未修改 shader 算法。
- `LAVFilters64`：LAV Filters 0.83.0 x64，采用用户提供的 `LAVFilters-0.83-x64.zip`（SHA-256 `0126982f47157bb86a6dbb43c4f332f7f98beba9ad552c19b65f9db2e7d4f186`）。仅按独立 DLL/AX 运行时加载；上游 https://github.com/Nevcairiel/LAVFilters ，对应源码为0.83版本，GPL许可 `COPYING` 随运行时保留。
- `madVR09217`：从用户现有 PotPlayer madVR 目录复制，专有软件，保留目录内 license.txt；不是本项目开源代码。播放器通过 DirectShow 加载随附 madVR64.ax，不注册系统。
- 早期仅在本地携带；本轮完整便携包包含上述现有运行时与许可，源码仓库仍不包含这些二进制。清理后的资源 SHA-256 随包记录。

- `anime4k-a-fast.glsl`：官方 Anime4K Windows Low-end Mode A (Fast) 的六段组合，算法未修改，保留上游版权 / MIT 等原文件许可；commit `7684e9586f8dcc738af08a1cdceb024cc184f426`。来源为 [bloc97/Anime4K](https://github.com/bloc97/Anime4K/tree/7684e9586f8dcc738af08a1cdceb024cc184f426)，完整许可保留在该 shader 文件头。Lite 的 HLSL 字节码由此文件离线转换，分发时保留 `licenses/anime4k-a-fast.glsl`，不改变 CNN 权重。
- `anime4k-no-cnn.glsl`：同一 Anime4K commit 的 Clamp_Highlights + Thin_HQ + Darken_HQ 组合，保留原 MIT 许可与系数；传统梯度 / DoG 线条处理，不含神经网络。来源同上，完整许可保留在 shader 文件头。精简版将该组合转换为 HLSL，额外增强沿用本项目 `assets/gpu-sharpen.py` 的两个亮度 shader；分发保留两个原始 GLSL 文件及项目许可。

## mpv 用户着色器库

`assets/mpv-shaders` 收录维护者指定的 mpv User Shaders 与 hooke007 列表中的 GLSL / hook 文件，按上游来源保留目录、版权头和许可证。`manifest.json` 固定每个源文件的 URL、修订、字节数和 SHA-256；相同内容只携带一份，其他来源列入 aliases。这些着色器不是本项目 MIT 许可的原创代码，遵循各文件/上游目录的许可。使用前请查看对应许可；上游未给单独许可的 gist 不另行宣称 MIT。来源见 `assets/mpv-shaders/manifest.json`，使用方式见 [Renderer 指南](docs/renderer.md)。

## 便携更新工具

- aria2-next 2.8.3：独立下载进程，GPL-2.0-or-later；[上游版本与对应源码](https://github.com/AnInsomniacy/aria2-next/tree/v2.8.3)，完整许可随包 `runtime/tools/aria2-COPYING.txt`。Windows x86_64 官方资产 SHA-256：`08afaf2a44811d38e7ce538da719ab06d6925bcaad1231ee7b92c497f58e5aac`。
- 7-Zip Zstandard 25.01 ZS v1.5.7 R4：本机 `C:/PortableSoft/7-Zip-Zstandard` 的 7z.exe / 7z.dll，用于 Zstandard Ultra 归档与更新解压；[对应源码](https://github.com/mcmilk/7-Zip-zstd/tree/v25.01-v1.5.7-R4)，完整许可随包 `runtime/tools/License.txt`，包含 LGPL / BSD 与 unRAR 限制。

## 1.0.4 本地增强版 FFmpeg

维护者提供的 `ffmpeg-autokey444-full.7z`（2026-10-03，SHA-256 `b56bcecdb5de1e768f14b2e18564dd052446b73e36af8903b043561c86684811`）包含FFmpeg及新增编解码依赖。实际构建启用 `--enable-gpl --enable-version3 --enable-nonfree`，不能将这一构建标作纯LGPL或自由可再分发版本。保留上游README、源码提交清单、构建脚本、补丁和配置于 `runtime/ffmpeg/build-info`；这些记录不等于完整对应源码。此轮仅更新本地运行时，未制作或发布该二进制包。

## 静态图片解码组件

- libjxl 0.12.0：BSD-3-Clause，固定提交 `a7a9c787341cf703dede03c2009fa460cae5e5df`，https://github.com/libjxl/libjxl 。静态编解码包含上游固定的 Brotli（MIT）、Highway（Apache-2.0 / BSD-3-Clause）、Little CMS（MIT）。源码与子模块由 `tools/jxl-runtime.cmake` 固定，完整许可、PATENTS、AUTHORS 随 `licenses/jpeg-xl-LICENSE.txt` 分发，来源为 `assets/jpeg-xl-LICENSE.txt`。不带命令行工具或 JPEG 转码依赖。

- libdeflate 1.25：MIT，https://github.com/ebiggers/libdeflate 。RGBA8 PNG 快速路径静态链接，版本及 SHA-256 固定于 `tools/image-runtime.cmake`；许可全文随 `IMAGE-LICENSE.txt` 分发。不增加用户需安装的 DLL。

- 图层 PSD/PSB 模块使用 zlib 1.3.2，Jean-loup Gailly / Mark Adler，zlib 许可；未修改的最小压缩/解压源文件位于 `third_party/image-zlib`，来源为 libjpeg-turbo 3.2.0 的 spng 内含副本。静态链接，无新增运行时 DLL；完整许可随 `licenses/image-zlib-LICENSE.txt` 分发。PSD 解析、工具与编辑核心为本项目 MIT 自有实现，未复制 GIMP GPL 或闭源 Photopea 代码。

- libavif 1.4.2：BSD-2-Clause，https://github.com/AOMediaCodec/libavif 。通过官方源码与 dav1d 静态链接；构建时仅扩大显式图像像素上限，保留网格、格式、尺寸算术与码流检查。依赖版本和 SHA-256 固定于 `tools/image-runtime.cmake`。
- dav1d 1.5.3：BSD-2-Clause，https://code.videolan.org/videolan/dav1d 。Windows MinGW 静态库来自 MSYS2；不增加用户需安装的解码器。
- libyuv 1924：BSD-3-Clause，Chromium libyuv commit `644251f252a84bf8ce91ff0aca86a9b16b069ab8`（libavif 1.4.2推荐修订），使用当前MinGW静态编译SIMD色彩转换。源码镜像及SHA-256固定于 `tools/image-runtime.cmake`；完整许可在 `IMAGE-LICENSE.txt`。
- 完整许可证见随包 `IMAGE-LICENSE.txt`（源文件 `assets/image-runtime-LICENSE.txt`）。libavif 的内置 libyuv 通用转换代码许可也包含于其中。

- 图片 JPEG 直解路径静态链接 libjpeg-turbo 3.2.0（官方源码 SHA256 `980dd81f425082aa6d7c9e47fef27554ce7a9ffc8e2f6e863b97d263c5c50858`，使用当前 MinGW 和 NASM 2.16.03 编译）；BSD/IJG/zlib 许可全文随 `image-runtime-LICENSE.txt` 分发。使用精确 IDCT 和正常色度上采样，不启用 FASTDCT/FASTUPSAMPLE。

## API20 静态音频组件

FFF.Native 的 IAMF / OBR 构建静态链接 libiamf、OAR/OBR、Abseil、Eigen、PFFFT、FLAC、Opus、FDK-AAC。固定源与构建见 [构建说明](docs/native-api20-build.md)；许可全文保留在 `third_party/native-api20/`（发布目录 `licenses/native-api20/`）。IAMF/OAR 采用其上游许可，OAR 同时附 PATENTS；Abseil 为 Apache-2.0，Eigen 使用 MPL2 覆盖的路径，PFFFT 为其 FFTPACK 许可，FLAC/Opus/FDK-AAC 各依自身许可。FDK-AAC 不包含专利授权，重新分发须保留其完整通知。未静态链接 GoogleTest。

预设社区下载协议与策略参考 MIT 许可的 3fui-preset-community / VideoEnhancer，Qt 实现位于 `src/ui/PresetCommunityDialog.cpp`；原始许可保留在 `third_party/preset-community-LICENSE.txt`。

## VapourSynth R83 RC1 runtime update (1.0.11)

The Windows runtime uses the official VapourSynth R83 RC1 ABI3 wheel (LGPL-2.1-or-later), BM3D 11.0 (MIT), BM3Dvk2 1.0 (GPL-3.0), and BestSource 22 (MIT; its bundled FFmpeg build carries additional FFmpeg licensing). Sources: https://github.com/vapoursynth/vapoursynth/tree/R81, https://github.com/HomeOfVapourSynthEvolution/VapourSynth-BM3D, https://github.com/HolyWu/VapourSynth-bm3dvk2, https://github.com/vapoursynth/bestsource. Package license texts and the pinned component hashes are installed under `runtime/python/Lib/site-packages/vapoursynth/licenses/` and `runtime-components.json`.

## 1.1.0 本地资源更新

- 3FP 固定 main `72af915f8bf2567155c1f87851a6fa263f73b14f`，MIT；本地汇总补丁见 `patches/3fp-vsp-1.1.0.patch` 与 `patches/3fp-vsp-1.1.0-network-proxy.patch`。
- PhotoCraft 0.24.6 固定 `3d66f4ef4448acd3ff969884df052d4b8cacf2f7`，保留上游 MIT/Apache、字体/图标/词典声明及本地集成补丁，不修改模型或导出算法。
- Qt ImageFormats 6.10.2 TIFF 插件使用对应 Qt 源码与内含 libtiff；完整许可随 `licenses/qtimageformats` 分发，构建入口见 `tools/build-extra-imageformats.ps1`。
- Qwen3-ASR-0.6B INT8、sherpa-onnx、numpy 与 Python 放在独立 AI-Subtitles ZIP；来源、精确文件哈希及各依赖许可证在包内 `SOURCES.json` / `resource-manifest.json` / `licenses`。
- 单帧 NCNN 使用用户已安装 VideoEnhancer 的 upscale-ncnn-py 1.2.0 Windows CPython 3.12 wheel 与 Param-Bin 模型资源，未引入 Torch；wrapper BSD-3-Clause 原许可和元数据保留于 `runtime/ncnn/licenses`。模型文件逐项哈希见该目录 manifest，模型各依原作者许可，不统一标作本项目 MIT。
- 新增 havsfunc/adjust/nnedi3_resample/vsutil/mvsfunc 脚本与 FFT3DFilter、MiscFilters API4 DLL；保留原文件版权头、包 dist-info 和运行时哈希。旧 API3 插件未加入本轮运行目录。

## PawnIO.Modules

CPU 功耗读取使用 PawnIO.Modules 0.2.11 的原始签名模块（LGPL-2.1-or-later），来源、哈希、版权与完整源码获取入口见 [assets/pawnio/NOTICE.md](assets/pawnio/NOTICE.md)，许可见 [COPYING](assets/pawnio/COPYING)。运行包将说明和许可放在 `licenses/PawnIO-Modules/`；驱动和 PawnIOLib.dll 复用用户已有安装。NVIDIA 功耗接口动态读取已安装的 NVML，不随包重新分发驱动库。

LibRaw 0.21.4: camera RAW development, dynamically loaded by FFF.Native.dll. Source: https://github.com/LibRaw/LibRaw/tree/0.21.4 . LGPL-2.1 / CDDL-1.0 dual license; bundled notices and source revision: `licenses/libraw/`.
## TrueToneCap 桌面颜色策略参考

截图颜色分类与桌面最大 RGB 饱和策略参考 [TrueToneCap](https://github.com/luoye-cpu/TrueToneCap/tree/a855dc21ed6c81ddb762a03c8dd3bf684159e278)，固定提交 `a855dc21ed6c81ddb762a03c8dd3bf684159e278`，Copyright TrueToneCap contributors，Apache-2.0。策略改写位于 `src/color/ScreenshotColor.h`（2026-11-17，C++ 类型、非有限值和 signed RGB 处理）；许可见 [third_party/truetonecap/LICENSE](third_party/truetonecap/LICENSE)。未复用其二进制、模型、WinUI 或旧 Qt sidecar。根项目 MIT 许可保持不变。

### 1.2.6 扩展插件与版本管理

扩展包来自 [VSRepo](https://github.com/vapoursynth/vsrepo) 所列上游和 PyPI。原始发布地址、归档校验值和使用的成员见 [vs-extensions.json](tools/vs-extensions.json)，在完整版中为 `tools/vapoursynth/packages.json`。含 NVIDIA CUDA NVRTC、VSZip、DFTTest2 和社区脚本等，依赖各自许可。归档提供的许可文件随对应扩展部署，重新分发前需单独核对第三方许可。

FFmpeg 版本管理参考 [3FUI 10e73ad](https://github.com/Lake1059/FFmpegFreeUI/tree/10e73ad0ad42e44795b60217cb483ad63425642a) 的目录分组和功能分配方式，用 Qt 实现。
