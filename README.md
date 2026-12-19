# Mosaic on Taskbar · Windows 11 x64

在每个任务栏的空闲区域显示点阵、彩色 Emoji 或双行文字。关闭小组件后也可使用。

## 选择版本

| 用途 | 单文件程序 | 诊断 |
|---|---|---|
| 日常使用 | `MosaicTaskbar.exe` | 不创建或写入诊断文件 |
| 排查问题 | `MosaicTaskbarDiagnos.exe` | 同目录 `Taskbar.log` 和原生窗口快照 `TaskbarTree.txt` |

只需复制其中一个 EXE。两者使用相同参数，均为无控制台的 Windows GUI 程序。第一次运行后进程常驻，后续命令更新已有进程。每个登录会话只允许一个版本运行。切换目录、版本或升级前，请从原路径运行对应程序并传入 `--exit`。从旧 DLL 版本首次迁移时，如 Explorer 中仍有旧显示，请先清屏并手动重启一次 Windows 资源管理器。

~~~powershell
.\MosaicTaskbar.exe "深圳天气晴朗"
.\MosaicTaskbar.exe "CPU·25%"
.\MosaicTaskbar.exe
~~~

每个参数对应一个区域，从 1 开始。参数内的第一个中点 `·`（U+00B7）分隔 Normal 的两行，其后的中点保留。没有中点时使用 Mosaic。每次发送替换全部位置，省略或留空的位置清除，超出当前区域数量的参数不参与绘制。无参数清屏并保持接收。运行 `MosaicTaskbar.exe --exit` 释放子窗口并退出。Explorer 重启后，常驻程序会重新发现任务栏并恢复最后一次请求。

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

程序按 Shell 进程和窗口类发现 `Shell_TrayWnd`、`Shell_SecondaryTrayWnd`，在每条任务栏下直接创建一个由本 EXE 管理的禁用子窗口。窗口只在有内容的空闲区内可见，不激活、不置顶到桌面，不改变原生按钮、任务栏样式或 Explorer 进程内的代码。窗口区域和 Composition 视口同步裁剪。

首帧采用原生 Start、任务列表和托盘的物理边界。后台线程通过 UI Automation 批量读取控件，补充小组件、搜索、应用图标等占位。窗口、显示器、Start 或桥接窗口变化时会丢弃不匹配的测量。原生控件信息不完整时可能暂时留空或需要等待下一轮测量。全程无需订阅 XAML 视觉树。

- Normal：DirectWrite TextLayout → Glyph Outline → CompositionPathGeometry → ShapeVisual。保留双行、主题和 upright 竖排。混合方向使用 18 DIP 字格及常见组合字符分组。支持 DirectWrite COLR/CPAL 彩色矢量 Emoji（如 😄），不支持的色彩格式仍使用单色轮廓。小字号 ClearType 不保证与原 TextBlock 完全相同。
- Mosaic：DirectWrite Alpha/彩色字形图层 → Columns + 稀疏颜色点 → CompositionPathGeometry → ShapeVisual。普通文字保持原亮灭采样，每个有墨迹的普通字形在骨架端点中随机着色一个点，闭合字形优先选转折点。COLR/CPAL Emoji（如 😄）按字体调色板逐点选择主色，同色点合并为单个几何/画刷。保留 2×2 物理像素、1px 间隔、滚动及混合 DPI/方向映射。变体选择符、肤色修饰、常见 ZWJ、旗帜序列合并采样。不支持的字体颜色格式仍使用单色，低分辨率不保证保留每个微小细节。
- Direct2D 仅在 src/geometry 中创建和处理与设备无关的路径，不负责绘制。不使用 D3D11、DrawingSurface、纹理或绘图上下文。Composition 在本地裁剪层内移动内容，横向向左，竖向向上。Normal 每秒 24 DIP、Mosaic 每 100ms 一列，不支持动画定位时按同一 epoch 计算位移。

## 构建与验证

默认一次构建两个独立 EXE。仅诊断目标定义 `TASKBAR_DIAGNOS`。正式版编译排除 `src/diagnostics`。两版均不需要项目 DLL，直接使用 Windows 自带的系统组件。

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


GitHub Actions 用 MinGW 和 MSVC 分别验证模块源码、合并源码。每轮 CTest 单独验证两个版本的 GUI 子系统、命令行、独立启动自检和文件输出。成功后从 `native-taskbar-release` 下载两个程序和各自的 SHA-256。构建或测试失败时也会尝试回写 `test_report.md`，按 Source 核对代码提交。

跨进程集成测试由独立测试进程创建三条模拟任务栏，检查两秒内子窗口可见、所属 PID、区域裁剪、更新、清屏、重建和退出。三屏分辨率、负坐标及六个区域另有几何和 Composition 测试。测试不操作真实 Explorer。实际显示受 Windows 版本、任务栏实现和系统负载影响。诊断版查看 `Taskbar desktop displayed=3/3` 和 `runtimeMs`，该计时从显示宿主初始化开始。可选的 `scripts/TaskbarSecurityReport.ps1` 仅手动执行时生成安全报告。

## 源码

入口在 `launcher`，单实例、消息窗口和显示生命周期在 `resident`，[消息协议](docs/interface.md) 在 `interface`。原生窗口与区域在 `taskbar`，只读测量在 `watcher`，点阵、几何和显示分别在 `mosaic`、`geometry`、[composition](docs/composition-migration.md)，日志在 `diagnostics`。

### 常驻性能和验证范围

GUI 线程负责消息、子窗口和 Composition。每个区域使用同一份 Scene 描述，后台线程准备 Normal 轮廓或 Mosaic 采样和分色路径，只有最新一批 PreparedScene 能提交。重复文本按模式、方向、行数等复用，两类缓存各保留最近 16 项，超过 128 个 UTF-16 代码单元的内容跳过缓存。清屏时请求清空缓存。以后扩展精灵可沿用这一准备和提交过程，当前命令行仍只支持文字和点阵。

监听任务栏所属进程的窗口事件，合并变化后约 40 ms 复查。稳定时每 1.2 秒兜底，准备或等待测量时每 100 ms 检查，清屏停止计时。UIA 在独立线程运行，支持 IUIAutomation2 时请求 500 ms 连接和事务超时，超过 900 ms 的结果丢弃，退出最多等待测量线程 150 ms。跨进程父子窗口仍可能共享输入队列，不能保证 GUI 线程本身挂死时 Explorer 不受影响。

运行常驻程序后分别在清屏、静态、滚动三种状态下执行以下命令，比较相同采样时间的结果。

~~~powershell
.\scripts\benchmark.ps1 -Seconds 30
ctest --test-dir out/build/x64-mingw -R "taskbar_(scene_benchmark|process_metrics)" -V
~~~

第一条输出进程 CPU 占整机比例、采样期间私有内存及工作集峰值、各 GPU 引擎利用率之和的平均值。可用 -ProcessId 指定进程。GPU 总和可超过 100%，不含 DWM，缺少计数器时为 null。第二条对合成负载测试冷、热字形准备时间和进程采样，不代表实机帧率。

自动测试使用模拟父窗口，覆盖耗时准备期间的跨进程响应、禁用子窗口命中、Start 和托盘区域、隐藏恢复、模拟混合 DPI 以及 UIA 阻塞退出。实机仍需检查空白区域右键菜单、任务栏按钮点击和拖动、自动隐藏边缘唤醒，以及切换缩放后的点阵和裁剪。
