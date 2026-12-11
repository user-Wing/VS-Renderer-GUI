# 用 Qt Designer 编辑 Renderer 首页

在仓库根目录用下面的命令打开 [RendererPage.ui](../src/app/RendererPage.ui)。先从本机 Renderer 导出当前明暗样式，再交给 Qt Designer。按 **Ctrl+R** 查看无编辑网格的窗口预览。

```powershell
$style = Join-Path ([IO.Path]::GetTempPath()) 'vsr-designer.qss'
$renderer = (Resolve-Path '.\dist\VS-GUI-Full\VSRenderer.exe').Path
$process = Start-Process $renderer -ArgumentList '--designer-style', ('"{0}"' -f $style) -WindowStyle Hidden -Wait -PassThru
if ($process.ExitCode -ne 0) { throw 'Renderer stylesheet export failed' }
& 'C:/Private/Soft/QT/6.10.2/mingw_64/bin/designer.exe' -stylesheet $style (Resolve-Path '.\src\app\RendererPage.ui').Path
```

1. 在对象查看器展开 `rendererContent`。它包含滤镜和时间组列、高级参数和处理链列、比较和播放区。选中布局可修改边距、间距和伸缩系数。原生视频、滤镜表单、主题图片和实时读数由运行时提供，Designer 显示工作台的空闲样例。
2. 调整底栏时选 `controlRow`。两侧等宽，中央是 `rendererPlay`。六个播放按钮的宽度由表单的 `minimumSize` 与 `maximumSize` 定义，图标和下拉文案也来自表单。保持六个按钮之间的间距一致，额外空白由外侧两个 spacer 吸收。缩放下拉随预览区的可用宽度伸缩，其选项顺序和 C++ 的算法编号一一对应。
3. 用 Ctrl+S 保存，再重新构建 `VSRenderer`。CMake 自动从 `.ui` 生成头文件。现有控件的 `objectName` 用于绑定按钮、找回状态和测试，改名时同步 C++ 引用。共用顶栏、页面导航和状态栏在 `MainWindow.cpp` 管理。

```powershell
& 'C:/Private/Soft/QT/Tools/CMake_64/bin/cmake.exe' --build --preset windows-mingw-release --target VSRenderer
.\build\mingw-release\VSRenderer.exe
```
