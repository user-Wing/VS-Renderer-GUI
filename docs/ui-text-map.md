# VSR / VSP 界面文字位置索引

按本次修改后的源码定位（2026-11-13）。手工编辑后行号会移动，优先按表中的原文/函数名搜索。此索引只记录位置，不会修改 `PlayerSettings.cpp`。

## 先区分修改方式

- C++ 中的 `QStringLiteral("中文")`、`tr("中文")`、`setText(...)` 等需要重新编译相应 EXE 才生效。
- 当前中文主要取 C++ 原文；`zh_CN.json` 是对照清单，单改该 JSON 不会替换所有中文界面。英文按中文键从 `en_US.json` 查找，运行目录 `languages/en_US.json` 可覆盖内置英文对照。改中文键时也应同步两份源码语言 JSON。
- 开机引导、菜单分类/算法说明有可编辑的运行时 `preset-descriptions.json`。Full 位于 `vpy/preset-descriptions.json`；Lite 位于播放器配置目录。已有文件优先，修改资源默认值不会覆盖旧文件。引导文字见其中 `playerGuide/center/text`（你截图的“完整版”也来自这里）。
- 英文退出按钮为 Save / Don't Save / Cancel，中文为保存 / 不保存 / 取消；标准按钮对应 `PlayerLanguage.cpp` 的映射表。

## Renderer 界面验收规则

- 「高级参数」中的标题、说明、标签、输入控件和范围列表默认透出父容器。明暗主题和自定义背景使用同一规则。输入边线、焦点、选中和弹出下拉层保留清晰反馈。覆盖有无主题背景的实际渲染，缩窄面板检查文字及输入值。
- 作用范围工具栏固定为「作用范围　复选框　图形下拉　+　−」。复选框紧跟标题，图形下拉紧邻加号左侧。加号和画面拖选按当前图形创建范围，减号删除当前行。点击或编辑行内输入时应选中该行。
- 范围列表每行显示图形名。矩形和直角三角形分别使用「左上 (X,Y)」「右下 (X,Y)」两个可直接录入的字段。三角形方向下拉与右下坐标同一行，选项依次为左上、右上、左下、右下、全部。圆形同一行显示圆心 (X,Y) 和半径。
- 着色器框选模式只提供输出倍率和范围。倍率用于执行着色器，合成前恢复节点输入尺寸。测试 2× 输出回到 1× 并检查选区外像素。
- 视频区域以不透明深色承载画面和黑边，主题图仅画在工作区背景。框选只画边线。用带主题图的实窗拖选，检查选区内和黑边像素。
- 底栏把文件操作和拖动／框选工具分组并留额外间距。「关键帧、逐帧、播放、逐帧、关键帧、解码」的按钮宽度固定，任意两个相邻按钮间距为 6 个逻辑像素。伸缩空间位于按钮组外，播放按钮中心与并排预览的中线对齐。
- 首页静态尺寸、图标和布局从 `RendererPage.ui` 读取。用同尺寸的 Designer 预览和运行时窗口验收底栏，改静态属性时直接改表单。
- 右键按下框选按钮切换矩形与圆形并选中框选工具。圆形模式在原视频中以按下位置为圆心、拖动距离为源像素半径，预览圆边在可见视频内裁切。裁切滤镜使用矩形模式。
- 有三个或四个画面时，每格标题按路名实际宽度分配空间，深色标题旁的下拉箭头有明显反差。浅色底块以 24×26 逻辑像素区域的中心绘制，宽高均取该区域的 80%，整块路名选择器均可点击。标题控件完整位于标题栏内，缩窄时优先保留路名。选择已显示的路应交换位置，差异路参与同步视图和播放，截图只取右击时的那一路。
- 减路确认框在系统标题栏完整显示「移除当前路」。同时显示原视频、常规路和两条差异路时，增删隐藏空白路应保留两条差异路的画面。
- 移动工具保留低倍率下的拖动倍率。以鼠标屏幕位移计算两轴，单方向拖动不改变另一轴。当前画面在某轴完全放得下时，不向其他路同步该轴的抖动。
- 时间组双击或 F2 就地改名，秒与帧输入一行，源帧说明放悬停提示。「新建时间组」「按帧新建」「删除」一行，按文本宽度排列。下方路选择栏与「新建时间组」左对齐，选择栏与四个路按钮左右同边距，按钮之间留空隙。切换工作区时顶部栏与侧栏坐标保持一致。
- 首次渲染预览和 HLSL 回退都保留正在编辑的路、时间组和滤镜。用已有前序滤镜的处理链验收框选着色器，确认高级参数仍停在该节点，截图合成尺寸仍为节点输入尺寸。
- CodecScope 通过侧栏和工作台工具栏进入同一个 Qt 页面。核对原版的顶部操作区、帧时间轴、单元列表、五个标签及底部 HDR／警告区。用长片验证片尾语法与预览，切换 Preview 和 Syntax 时检查视频边界与语法控件。
- 社区下载页底部的下载位置独占一行，路径框填满剩余宽度。选择文件前可浏览或直接填写路径，重开后恢复已保存的路径。

## 源码位置

| 程序 | 文字区域 | 文件与行号 | 搜索锚点 |
|---|---|---|---|
| VSR | 窗口标题 | [src/app/MainWindow.cpp:131](../src/app/MainWindow.cpp#L131) | `setWindowTitle(QStringLiteral("VS Renderer` |
| VSR | 左侧四个页面名称 | [src/app/MainWindow.cpp:171](../src/app/MainWindow.cpp#L171) | `button->setText(i == 0` |
| VSR | 左侧 BD / Agent / 设置名称 | [src/app/MainWindow.cpp:199](../src/app/MainWindow.cpp#L199) | `bdButton->setText` |
| VSR | 导航图标图形、颜色与线宽 | [src/ui/NavigationIcons.h:10](../src/ui/NavigationIcons.h#L10) | `inline QIcon navigationIcon` |
| VSR | 展开按钮图标、文字位置和控件高度 | [src/app/MainWindow.cpp:90](../src/app/MainWindow.cpp#L90) | `class NavigationButton` |
| VSR | 顶部工具栏按钮 / 菜单提示 | [src/app/MainWindow.cpp:489](../src/app/MainWindow.cpp#L489) | `void MainWindow::buildToolbar` |
| VSR | 左侧源文件、滤镜目录标题 | [src/app/MainWindow.cpp:557](../src/app/MainWindow.cpp#L557) | `QWidget *MainWindow::buildSidebar` |
| VSR | 高级参数区域标题 | [src/app/MainWindow.cpp:673](../src/app/MainWindow.cpp#L673) | `QWidget *MainWindow::buildParameterPanel` |
| VSR | 滤镜名称、参数名及算法说明 | [src/graph/FilterCatalog.cpp:14](../src/graph/FilterCatalog.cpp#L14) | `namespace vsr` |
| VSR | 参数说明标签及 GLSL 预览/导出提示 | [src/ui/ParameterEditor.cpp:205](../src/ui/ParameterEditor.cpp#L205) | `shaderPreviewExportHint` |
| VSR | 时间组、帧号与左下角单行说明 | [src/app/MainWindowTimeGroups.cpp:53](../src/app/MainWindowTimeGroups.cpp#L53) | `QWidget *MainWindow::buildTimeGroups` |
| VSR | 处理路名称与显示/隐藏 | [src/app/MainWindowRoutes.cpp:27](../src/app/MainWindowRoutes.cpp#L27) | `routeChoice_->clear()` |
| VSR | 预览区标题、CPU/GPU/丢帧文字 | [src/app/MainWindow.cpp:708](../src/app/MainWindow.cpp#L708) | `QWidget *MainWindow::buildWorkspace` |
| VSR | 底部播放、时间/帧号操作区 | [src/app/MainWindow.cpp:763](../src/app/MainWindow.cpp#L763) | `QWidget *MainWindow::buildTransport` |
| VSR | 状态栏入口与后续动态状态 | [src/app/MainWindow.cpp:1255](../src/app/MainWindow.cpp#L1255) | `void MainWindow::setStatus` |
| VSR | 退出保存弹窗标题与正文 | [src/app/ProjectProtection.inc:52](../src/app/ProjectProtection.inc#L52) | `项目尚未保存` |
| VSR | 导出窗口文案和编码状态 | [src/ui/ExportWindow.cpp:49](../src/ui/ExportWindow.cpp#L49) | `ExportWindow::ExportWindow` |
| VSR | 图像分析比对页 | [src/ui/AnalysisPage.cpp:39](../src/ui/AnalysisPage.cpp#L39) | `AnalysisPage::AnalysisPage` |
| VSR | Agent 页面固定文字 | [src/ui/AgentPage.cpp:69](../src/ui/AgentPage.cpp#L69) | `AgentPage::AgentPage` |
| VSP | 窗口标题、打开文件及状态消息 | [src/player/PlayerWindow.cpp:121](../src/player/PlayerWindow.cpp#L121) | `PlayerWindow::PlayerWindow` |
| VSP | 底栏播放、音量、时间/帧号与提示 | [src/player/PlayerControls.cpp](../src/player/PlayerControls.cpp) | 静音图标由 `volumeIcon` 直接渲染，深色底栏需检查静音、未静音及各自悬停时的对比度 |
| VSP | 设置页（你正在手改的文件） | [src/player/PlayerSettings.cpp:128](../src/player/PlayerSettings.cpp#L128) | `void PlayerWindow::showSettings` |
| VSP | 右键菜单名称与提示 | [src/player/PlayerMenus.cpp:75](../src/player/PlayerMenus.cpp#L75) | `void PlayerWindow::showContextMenu` |
| VSP | 模型档位、补帧名称和算法徽标 | [src/player/PlayerProfiles.cpp:61](../src/player/PlayerProfiles.cpp#L61) | `QStringList PlayerWindow::qualityNames` |
| VSP | Tab 视频信息及音频说明 | [src/player/PlayerInfo.cpp:24](../src/player/PlayerInfo.cpp#L24) | `void PlayerWindow::updateInfo` |
| VSP | Tab 信息框下拉框、透明度等 | [src/player/PlayerInfoPanel.h:36](../src/player/PlayerInfoPanel.h#L36) | `audioMode_->addItems` |
| VSP | 功耗状态文字 | [src/player/PowerSensors.h:16](../src/player/PowerSensors.h#L16) | `PawnIO` |
| VSP | 无视频时引导文字（源默认值） | [assets/player-guide.json:3](../assets/player-guide.json#L3) | `"text"` |
| VSP | 引导读取、布局、绘制 | [src/player/PlayerIdleGuide.h:15](../src/player/PlayerIdleGuide.h#L15) | `class PlayerIdleGuide` |
| VSP | 菜单分类说明（源默认值） | [assets/player-menu-descriptions.json:1](../assets/player-menu-descriptions.json#L1) | `{` |
| 共用 | 中文/英文切换与语言文件读取 | [src/player/PlayerLanguage.cpp:15](../src/player/PlayerLanguage.cpp#L15) | `PlayerLanguage::PlayerLanguage` |
| 共用 | 保存/不保存/取消等 Qt 标准按钮翻译 | [src/player/PlayerLanguage.cpp:27](../src/player/PlayerLanguage.cpp#L27) | `static const QHash` |
| 共用 | 英文对照、对应中文键 | [assets/languages/en_US.json:1](../assets/languages/en_US.json#L1) | `{` |
| 共用 | 中文对照清单 | [assets/languages/zh_CN.json:1](../assets/languages/zh_CN.json#L1) | `{` |
| 共用 | 页面主题编辑器文字 | [src/ui/PageTheme.h:76](../src/ui/PageTheme.h#L76) | `inline bool editPageThemes` |
| 共用 | 关于页文字 | [src/ui/About.h:9](../src/ui/About.h#L9) | `label->setText` |

## 快速查某一句文字

```powershell
rg -n -F "你看到的文字" src assets
```

不要改占位符 `%1`、`%2`、`{...}`、JSON键名、控件 `objectName` 或参数ID；它们可能被代码和测试使用。纯文案改引号内的显示文字即可。
