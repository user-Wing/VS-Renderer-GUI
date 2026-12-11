# 用 Qt Designer 编辑 Renderer 首页

用 Qt Designer 打开 [RendererPage.ui](../src/app/RendererPage.ui)。在本机可以直接运行：

```powershell
& 'C:/Private/Soft/QT/6.10.2/mingw_64/bin/designer.exe' '.\src\app\RendererPage.ui'
```

1. 在对象查看器展开 `rendererContent`。它包含滤镜和时间组列、高级参数和处理链列、比较和播放区。选中布局可修改边距、间距和伸缩系数。原生视频和动态参数在 Designer 里用占位控件表示，运行时由 C++ 填入。
2. 调整底栏时选 `controlRow`。两侧等宽，中央是 `rendererPlay`。保持六个播放控制之间的间距一致。文件区先取可用宽度，额外空白由 `leftTransportSpace` 和 `rightTransportSpace` 吸收。「浏览…」和「打开文件夹」使用文字所需的固定尺寸。
3. 用 Ctrl+R 预览布局，用 Ctrl+S 保存。现有控件的 `objectName` 用于绑定按钮、找回状态和测试。改名时同步 C++ 引用和测试。
4. 在代码仓库根目录用项目的 Qt／MinGW 环境重新构建，启动构建目录里的 Renderer，检查不同窗口宽度和视频预览。CMake 自动从 `.ui` 生成头文件。项目共用的顶栏、页面导航和状态栏在 `MainWindow.cpp` 管理。

```powershell
& 'C:/Private/Soft/QT/Tools/CMake_64/bin/cmake.exe' --build --preset windows-mingw-release --target VSRenderer
.\build\mingw-release\VSRenderer.exe
```
