# Mosaic on Taskbar · Windows 11 x64

在每个任务栏的空闲区域显示点阵、彩色 Emoji 或双行文字。关闭小组件后也可使用。

## 选择版本

| 用途 | 启动程序 | 同目录动态库 | 文件日志 |
|---|---|---|---|
| 日常使用 | `MosaicTaskbar.exe` | `MosaicTaskbar.dll` | 不创建或写入诊断文件 |
| 排查问题 | `MosaicTaskbarDiagnos.exe` | `MosaicTaskbarDiagnos.dll` | `Taskbar.log`，观察到宿主后还会写入 `TaskbarTree.txt` |

两个版本使用相同的显示参数。请配套复制 EXE 和 DLL，勿交叉改名。首次升级或切换版本时，保存工作并通过任务管理器手动重启 Windows 资源管理器，然后重新发送内容。清屏不会卸载已驻留的 DLL，旧诊断文件不会自动删除。

~~~powershell
.\MosaicTaskbar.exe "深圳天气晴朗"
.\MosaicTaskbar.exe "CPU·25%"
.\MosaicTaskbar.exe
~~~

每个参数对应一个区域，从 1 开始。参数内的第一个中点 `·`（U+00B7）分隔 Normal 的两行，其后的中点保留。没有中点时使用 Mosaic。每次发送替换全部位置，省略或留空的位置清除，超出当前区域数量的参数不参与绘制。无参数清屏。Explorer 重启后需要重新发送。

以下示例使用 cmd.exe。Windows PowerShell 5.1 传参时可能丢掉空字符串，可从 cmd.exe 验证占位符。

| 参数 | 1 号区 | 2 号区 |
|---|---|---|
| `"今日天气·晴朗"` | Normal 双行 | 空 |
| `"今日天气" "晴朗"` | Mosaic | Mosaic |
| `"今日·天气" "晴朗"` | Normal 双行 | Mosaic |
| `"" "晴朗"` | 空 | Mosaic |


### 三屏验收

在 cmd.exe 中运行以下命令。需要日志时换用诊断版程序名。

    MosaicTaskbar.exe "a·g" "z" "v" "h" "dd" "hh"

| 同行显示器 | X 起点 | 居中时的区域 | 内容 |
|---|---:|---|---|
| A 副屏 1080×1920 | -3000 | 1、2 | Normal 的 a 和 g、点阵 z |
| B 副屏 1920×1080 | -1920 | 3、4 | v、h |
| C 主屏 1920×1080 | 0 | 5、6 | dd、hh |

每块有任务栏的屏幕独立划区，按物理屏幕从上到下分行，每行从左到右，从 1 编号。以剩余屏幕中最靠上的屏幕为基准，垂直重叠达到较矮屏幕高度一半时视为同行。居中时依次为按钮组左、右两区，居左时只有右区。区域内取扣除控件后最长的连续空间。被占满的区域保留编号。长文本只在所选区域内滚动。

## 显示与布局

每个 `Shell_TrayWnd` 或 `Shell_SecondaryTrayWnd` 窗口独立持有一个 Composition 桌面目标。首帧根据原生控件和 UI Automation 边界划区，无需等待 RootGrid。原生边界不足时可能暂时留空。后续 XAML 观察只负责精修布局，首次精修要求四次稳定测量。无法确认归属时保留原生布局。窗口重建后按新窗口重新关联。

- Normal：DirectWrite TextLayout → Glyph Outline → CompositionPathGeometry → ShapeVisual。保留双行、主题和 upright 竖排。混合方向使用 18 DIP 字格及常见组合字符分组。支持 DirectWrite COLR/CPAL 彩色矢量 Emoji（如 😄），不支持的色彩格式仍使用单色轮廓。小字号 ClearType 不保证与原 TextBlock 完全相同。
- Mosaic：DirectWrite Alpha/彩色字形图层 → Columns + 稀疏颜色点 → CompositionPathGeometry → ShapeVisual。普通文字保持原亮灭采样，每个有墨迹的普通字形在骨架端点中随机着色一个点，闭合字形优先选转折点。COLR/CPAL Emoji（如 😄）按字体调色板逐点选择主色，同色点合并为单个几何/画刷。保留 2×2 物理像素、1px 间隔、滚动及混合 DPI/方向映射。变体选择符、肤色修饰、常见 ZWJ、旗帜序列合并采样。不支持的字体颜色格式仍使用单色，低分辨率不保证保留每个微小细节。
- Direct2D 仅在 src/geometry 中创建和处理与设备无关的路径，不负责绘制。不使用 D3D11、DrawingSurface、纹理或绘图上下文。Composition 在本地裁剪层内移动内容，横向向左，竖向向上。Normal 每秒 24 DIP、Mosaic 每 100ms 一列，不支持动画定位时按同一 epoch 计算位移。

## 构建与验证

默认一次构建两个版本，共四个运行文件。CMake 同时在构建目录生成 `MosaicTaskbar.def` 和 `MosaicTaskbarDiagnos.def`，仅链接时使用。仅诊断版目标定义 `TASKBAR_DIAGNOS`。两种源码模式下正式版 EXE 和 DLL 均排除 `src/diagnostics`，仍使用 Windows 的 XAML 接入 API。

## 1. 默认：直接编译 src

    scripts\build_mingw.bat

默认 GCC 路径为 C:\Users\User\Projects\smallTools\x86_64-16.2.0-release-posix-seh-ucrt-rt_v14-rev1\mingw64\bin，可用第一个参数覆盖。只编译 src，输出到 out/build/x64-mingw，不调用 create_main，不生成根目录文件。使用 MinGW Makefiles、g++.exe、windres.exe 和 CTest。

### 缺少 C++/WinRT 头文件

GCC 版本相同不代表头文件相同。独立 MinGW-Builds 工具链可能没有 winrt/base.h。CI 使用 MSYS2 UCRT64 的 mingw-w64-ucrt-x86_64-cppwinrt，并提供 cppwinrt-headers artifact（编译期头文件）。在 PR 的成功 Actions 运行中下载该 artifact，解压到 out/deps/cppwinrt，确认文件 out/deps/cppwinrt/include/winrt/base.h 存在，再运行 build_mingw.bat。也可设置：

    set TASKBAR_CPPWINRT_INCLUDE=D:\cppwinrt\include

不必安装 MSYS2 或修改原 GCC 目录。如果独立 MinGW 缺少其他 Windows SDK 接口或导入库，仍需补齐兼容版本。CI 使用 MSYS2 GCC，不代表已测试所有 MinGW-Builds 发行包。无自动联网下载、无 MSVC 回退。

## 2. 可选：生成根目录双文件

    scripts\create_main.bat
    scripts\create_main.bat --check

生成 UTF-8 main.cpp/main.h，展开 src 的本地依赖。两个入口通过 TASKBAR_BUILD_LAUNCHER、TASKBAR_BUILD_DLL 宏选择。文件不引用 src，不提交 Git。需要整合模式时显式设置 TASKBAR_BUILD_MODULAR=OFF，例如在 MSVC 开发命令行：

    cmake -S . -B out/build/x64-release -A x64 -DTASKBAR_BUILD_MODULAR=OFF -DBUILD_TESTING=ON
    cmake --build out/build/x64-release --config Release
    ctest --test-dir out/build/x64-release -C Release --output-on-failure

默认 CMake 使用 src。整合模式在生成文件缺失时明确报错，不隐式生成。若只需要编译两套程序，可设 BUILD_TESTING=OFF。


GitHub Actions 用 MinGW 和 MSVC 分别验证模块源码、合并源码。每轮 CTest 对两个版本单独运行命令行、SDK 入口和 DLL 工厂检查，验证正式版目录没有新增文件、诊断版日志可读。成功后从 `native-taskbar-release` 下载四个运行文件和各自的 SHA-256。构建或测试失败时也会尝试回写 `test_report.md`，按 Source 核对代码提交。

三屏测试在本地测试窗口中创建三个 DesktopWindowTarget，检查六个区域和两秒预算。真实 Explorer 冷启动需另行实测。诊断版查看 `Taskbar desktop displayed=3/3` 和 `runtimeMs`，该计时从运行时创建开始。可选的 `scripts/TaskbarSecurityReport.ps1` 是独立工具，仅手动执行时生成安全报告。

## 源码

`src` 下按职责平铺模块目录。入口在 `launcher` 和 `bridge`，消息在 [interface](docs/interface.md)，原生窗口与区域在 `taskbar`，只读测量在 `watcher`，点阵、几何和显示分别在 `mosaic`、`geometry`、[composition](docs/composition-migration.md)，日志在 `diagnostics`。
