# VS Renderer / VS Player / VS Cap

![源码版本 1.2.7](https://img.shields.io/badge/source-1.2.7-blue) ![Windows x64](https://img.shields.io/badge/platform-Windows_x64-blue) ![MIT](https://img.shields.io/badge/license-MIT-green)

Windows 上的视频处理与播放工具，基于 C++20 / Qt Widgets：用 **VS Renderer** 编排 VapourSynth 滤镜、比较画面并导出，用 **VS Player** 播放视频、音频和图片（含 LibRaw 相机 RAW），用 **VSCap** 截图与标注。

[下载便携包](https://github.com/user-Wing/VS-Renderer-GUI/releases) · [ModelScope 下载源](https://modelscope.cn/datasets/ARXChem/Software-List/tree/master/VS-GUI) · [Renderer操作指南](https://www1.arxchem.top/docs/9-vs-renderer-vapoursynth) ·[Player操作指南](https://www1.arxchem.top/docs/8-vs-player-windows) · [更新日志](changelog.md)

**1.2.7** 支持 AV2 视频，完整版已带解码器。使用 VS 渲染器时，「渲染模式」默认优先 Vulkan，也可选择 D3D11 或实验性 D3D12 LinAlg。[播放设置与兼容条件](docs/player.md#av2-与渲染模式)

遇到 3FP 播放中断时，可在错误窗口查看原因并选择「保存日志…」。反馈前请检查日志中的文件名与错误详情，见[播放故障排查](docs/player.md#播放失败与日志)。

QQ交流群：1054097956

## 功能介绍

| 程序 | 使用场景 |
| --- | --- |
| VS Renderer | 按功能搜索并串联 [VapourSynth 工具](docs/vs-plugins.md)，可直接选常用值、手输参数或切换同名算法的实现，通过[ffmpeg版本管理](docs/renderer.md#ffmpeg-版本管理)分别指定播放、比对和导出版本。支持 [TV／PC 范围转换、去色带和色带评分](docs/renderer.md#色彩范围与去色带)。在画面上框选裁切、局部滤镜与着色器，通过 CodecScope 检查全片任意位置，可比较多路像素差异并按时间组导出。支持 VPY 预设、批量导出和 BD Remux |
| VS Player | 可[导入本地 FFmpeg](docs/player.md#ffmpeg-版本管理)，完整版与 Renderer 共用版本列表。播放本地媒体、网络链接与图片；音轨/双字幕、章节、逐帧与续播、截图、A–B 循环；循环段可送入 Renderer 时间组，可安装[资源管理器缩略图](docs/player.md#资源管理器缩略图)；Full 版本可选 VS 增强和补帧 |
| VSCap | 偶数尺寸框选与2像素步长调整、绘图和可编辑文字；剪贴板复制、多贴图、JXL/AVIF/PNG 保存 |

VS Renderer不需要你写任何代码即可配置强大的VS滤镜用于预处理视频。配置好的VPY脚本可以直接导入VS Player播放，要求Full版本。

## 安装与启动

需要通过VapourSynth保留浮点与HDR信息时，可使用“3FP 原生（色彩保留）”源；首次建索引及格式限制见 [色彩指南](docs/color-management.md)。

VS增强需使用配套Native内核；旧内核无法保留新增帧信息时会明确报不支持，避免静默丢失色彩或时间信息。

1. 下载便携包并完整解压到独立目录；Full 建议使用纯英文安装路径，避免 RIFE 模型加载的已知路径问题。
2. 运行 `VSRenderer.exe`、`vs-player.exe` 或 `vs-cap.exe`。**Full 随包提供 Qt、Python 和 VapourSynth，无需另行安装。**
3. 打开媒体后先使用 D3D11 或 Jinc 直通，再按需要启用增强；高级滤镜速度取决于素材、输出尺寸和硬件。

系统要求：Windows 10 22H2+ x64、支持 Direct3D 11 的显卡与驱动。RIFE 需要 Vulkan；AWJ 图片转换需要 AVX2，增强 FFmpeg 需要匹配的 CPU 指令集。

配套 FFmpeg 的固定来源、420 编码色彩修复及完整组件更新方式见[依赖说明](docs/dependencies.md)。单文件用户可从同版本 Full 包取得匹配的 `ffmpeg.exe`、`ffprobe.exe` 和根目录 shared DLL；[现有 FFmpeg 组件源](https://modelscope.cn/datasets/ARXChem/Software-List/tree/master/ffmpeg)中的旧包不能替代本版依赖。

| 分发形式 | 功能与运行要求 |
| --- | --- |
| Full | Renderer、Player、VSCap、VS 滤镜及完整编辑/可选后端；以所下载包的组件清单为准 |
| 单文件 `VS-Player.exe` | 独立播放器，支持内置 MoeSR-50K、Anime4K A CNN、AFast CNN、AFast 1X 及各自的额外增强档、D3D11/Jinc、兼容 GLSL/HLSL 导入、音视频字幕及图片查看；在程序旁的 `config/temp/` 临时解包，设置保存在外置 `config/player.ini`；需要外置 FFmpeg shared x64，配置方法见 [安装与更新](docs/portable-updates.md) |

Full 默认在本次登录中保持待机。单文件版默认随窗口退出，启动时检查更新，经确认后才会下载和重启。两项均可在基本设置中调整。两版都需要手动开启 Windows 登录自启。[待机和更新说明](docs/portable-updates.md)

请把程序放在可写目录。设置、历史、恢复快照和缓存集中在 `config` 文件夹。打开含 VPY 脚本的项目或快照时，只对可信来源确认加载。

从 1.0.13 起仅提供 Full 目录与单文件播放器，不再生成 PlayerLite 发行目录。早期 Lite 包仍按其对应说明使用。1.2.X版本大幅调整目录，可能需要重新安装。单文件已接入与完整版一致的 MoeSR 和六档 Anime4K 预设，无需 VapourSynth，可在右键“图像处理 → 上采样滤镜”或设置中选择。
## 快速上手

**视频处理**：在 Renderer 打开视频 → 添加滤镜或加载预设 → 选中处理路并点击“渲染预览” → 比较画面 → 保存预设或加入导出队列。可从 3FUI 插件将 FFmpeg 参数发送到已打开的 Renderer。 [Renderer 指南](docs/renderer.md)

**预览操作**：可自定义工作台快捷键，并从右键菜单给播放头所在的时间组添加滤镜。并排画面支持用 Player 打开源视频或处理结果，也可按各自分辨率复制整帧。 [Renderer 指南](docs/renderer.md#处理视频与时间组)

**项目恢复**：从「设置 → 快照和恢复」打开快照目录，或选择快照恢复到当前工作台。 [Renderer 指南](docs/renderer.md#项目保护帧时间组与独立编码2026-11-10)

**教程与社区**：从 Renderer 左侧进入。公开教程用目录树和章节树导航，论坛可在软件内登录、发帖和回复。Vditor 支持切换源码、即时渲染和所见即所得，右侧实时预览颜色、黑幕、公式与宽表。 [Renderer 指南](docs/renderer.md#论坛社区和设置)

**Cube 调色**：在 Renderer 将“Cube 调色”加入处理链。Player 可从右键导入 LUT，并将其应用到 SDR 图片或 Full 版本地 SDR 视频。工作色域默认自动识别。

**Agent 智能体**：从 Renderer 侧栏进入，发送按钮旁选择来源、模型与匹配的思考强度；执行过程默认折叠，正文集中呈现判断和结果。支持 Markdown 预览、运行中补充输入、`/` 命令、`@` 引用与 AI 自动协调子智能体，以及 Token / 上下文整理、Skills / 全局 AGENTS.md、MCP 和导入导出，见 [Agent 指南](docs/agent.md)。页面背景可独立设置。

可在“软件内操作”和“环境完全访问”之间切换；完整访问下，Agent 能读取、搜索和编辑本地文件、应用补丁、运行命令及管理长进程，视觉来源还可读取本地图像，并以原分辨率查看完整视频帧。视觉模型支持按秒数或帧号直接读取 VS 原片/处理后画面及局部裁剪，先汇报抽样发现的瑕疵，再建议滤镜；用法见 [视频画质初检](docs/agent.md#视频画质初检)。模型选择列表标明图像输入能力；运行中的对话可留在后台继续处理，同时新建、切换或导入导出其他对话。左侧会话可右键重命名，自定义分组并折叠；点击新对话立即显示一条空白会话，连续点击复用该会话。

![Renderer Agent 工作区](assets/agent-preview.png)

**媒体播放**：拖入媒体，`Space` 播放/暂停，`Enter` 或 `F11` 切换全屏，`Esc` 退出全屏，`Tab` 查看实际输出与运行信息。音轨、字幕、预设和设置在右键菜单；详细操作见 [Player 指南](docs/player.md)。本地高负载软解会在空闲时提前解码，策略非常激进会消耗大量内存。8K 高帧率 AV1 严重掉队时，可在接近当前播放位置的关键帧恢复视频从而追上速度，音频继续播放。按 `Tab` 可查看动态缓冲池和丢帧计数。 [缓冲策略说明](docs/native-api20-build.md#native-安全与缓冲契约)

**截图与图片**：在 VSCap 中设置截图/贴图热键，框选后调整选区并标注；“✓”复制到剪贴板，保存按钮选择格式与路径。播放器的图片工具栏可打开 PhotoCraft 或格式转换，见 [截图与图片指南](docs/capture-images.md)。

**打开BD文件夹或ISO文件**：集成libvlc库，Player 打开 BD 文件夹后选择节目或菜单模式；右键或列表可返回主菜单。需要无重编码封装时使用 Renderer 的 BD Remux 页面，见 [蓝光指南](docs/bluray.md)。

## 使用边界与配置

在 VS Player 和 VS Renderer 的「设置 → 实验性功能」可分别开启 D3D12 硬件解码与呈现、D3D12 Linalg 加速。后者仅用于内置 MoeSR-50K 的 1920×1080 SDR 输入，不需要同时开启前者。两项默认关闭，硬件不支持矩阵运算时保留 D3D11。

- **8K48 AV1 软件播放不保证逐帧实时**；持续算力不足时优先跟随播放时间，必要时跳过部分画面，避免整段明显慢放，实际范围见[测试台账](development/validation.md)。这是dav1d纯解码限制，软件解码48帧需要14700K以上的处理器。增强/补帧也没有通用实时保证。
- 原始高度 ≥2160p 时禁用内置MoeSR和Anime4K；D3D11/Jinc 可用，自定义 VPY 需自行评估负载。
- 默认使用3FP原生色彩处理；Full中的libplacebo仅供手动对照mpv，见 [色彩设置](docs/color-management.md)。
- 当前开发内核已同步3FP的自适应调度、硬解回退和音频缓冲优化；AI 字幕通过独立 Qwen3-ASR 组件启用。适用范围与验证见[内核说明](docs/performance-debugging.md#上游内核优化)。
- 图片使用 CPU 解码，动图当前显示首帧；过深或超出合成预算的 PSD 图层组会明确拒绝；复杂 PSD/RAW 支持以编辑器实际能力为准。
- Player、Renderer 和 Cap 的设置分别保存在程序旁的 `config/player.ini`、`config/renderer.ini` 和 `config/cap.ini`。更新前保留自定义 VPY、项目、截图及配置，按 [更新说明](docs/portable-updates.md) 操作。
- NCNN, LAV, MadVR为第三方在线安装组件，不内置。

页面背景支持即时应用、主题库及 ZIP/7z 导入、ZIP 导出，分发包不预装背景；三／四路预览可用同位置滑块比较。图片导出支持比例尺寸和内置HLSL重新采样，Full另可选内置GLSL；单文件版使用 FFmpeg，支持固定质量和 SSIM 自动搜索。设置中的便携Pareto图入口和功耗显示要求见 [Player 指南](docs/player.md)。

## 数据与安全

论坛可选择记住登录。应用将会话凭据用当前 Windows 用户的 DPAPI 加密保存，登录密码仅提交给论坛源站。

Agent 来源密钥、MCP 环境变量与请求头保存在当前 Windows 用户的本地加密配置中；对话、技能、全局指令和子任务记录保存在程序旁的 `config/agent/`，发送时会交给所选端点。MCP 通过用户连接的外部服务扩展能力，查询子任务与允许修改的子任务分别调度；来源及凭证导出范围见 [Agent 数据说明](docs/agent.md#数据与兼容边界)。

OpenNGU 本地模型支持 BT.709 SDR 上采样，主直通优先 OpenNGU，第二上采样默认 Jinc；Renderer 主预览与图像分析比对页也可选择 OpenNGU 放大，缩小默认回退 D3D11 原生直通。使用方法见 [Player](docs/player.md) 与 [Renderer](docs/renderer.md)。1.2.1 的 Full 压缩包和单文件播放器均随附 OpenNGU。

## 开发与反馈

独立工具：[超分算法 Pareto 图模板](tools/sr-pareto/README.md)，编辑 JSON 即可在本地 HTML 中比较算法质量与算力；Preview 模型可隐藏，且不计入前沿。

[项目地图](project.md) 说明架构和改动入口，[界面文案索引](docs/ui-text-map.md) 列出 VSR/VSP 文字的源码行号，[构建指南](docs/dependencies.md) 说明开发环境，[性能排查](docs/performance-debugging.md) 说明如何复测。反馈问题请提供软件/包版本、Full 或单文件播放器、实际解码与输出模式、素材元数据、复现步骤和日志。

源码采用 [MIT License](LICENSE)，第三方组件按各自许可证分发，见 [第三方声明](THIRD_PARTY_NOTICES.md)。
