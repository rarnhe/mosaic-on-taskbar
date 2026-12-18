# Mosaic on Taskbar · Windows 11 任务栏空闲区域显示

唯一业务源码为 **src/**。根目录 main.cpp 和 main.h 是可选生成产物，不再提交 Git。

## 目录

    src/
      diagnostics/   日志与异步队列
      interface/     版本化 IPC、文字模型、精灵时间轴
      launcher/      启动与命令行发送
      ui/
        bridge/      Explorer 接入与原生宿主生命周期
        watcher/     原生控件只读观察
        taskbar/     独立区域、编号与目标选择
        geometry/    Direct2D 几何接口
        mosaic/      DirectWrite 点阵采样
        composition/ 显示、裁剪、动画
    scripts/
      build_mingw.bat
      create_main.bat
      create_main.ps1
      TaskbarSecurityReport.ps1
    out/build/x64-mingw/    本地 GCC 编译输出（忽略）
    out/deps/cppwinrt/     可选本地编译期头文件（忽略）

## 1. 默认：直接编译 src

    scripts\build_mingw.bat

默认 GCC 路径为 C:\Users\User\Projects\smallTools\x86_64-16.2.0-release-posix-seh-ucrt-rt_v14-rev1\mingw64\bin，可用第一个参数覆盖。只编译 src，输出到 out/build/x64-mingw，不调用 create_main，不生成根目录文件。使用 MinGW Makefiles、g++.exe、windres.exe 和 CTest。

### 缺少 C++/WinRT 头文件

GCC 版本相同不代表头文件相同。独立 MinGW-Builds 工具链可能没有 winrt/base.h。CI 使用 MSYS2 UCRT64 的 mingw-w64-ucrt-x86_64-cppwinrt，并提供 cppwinrt-headers artifact（编译期头文件）。在 PR 的成功 Actions 运行中下载该 artifact，解压到 out/deps/cppwinrt，确认文件 out/deps/cppwinrt/include/winrt/base.h 存在，再运行 build_mingw.bat。也可设置：

    set TASKBAR_CPPWINRT_INCLUDE=D:\cppwinrt\include

不必安装 MSYS2 或修改原 GCC 目录；如果独立 MinGW 缺少其他 Windows SDK 接口或导入库，仍需补齐兼容版本。CI 使用 MSYS2 GCC，不代表已测试所有 MinGW-Builds 发行包。无自动联网下载、无 MSVC 回退。

## 2. 可选：生成根目录双文件

    scripts\create_main.bat
    scripts\create_main.bat --check

生成 UTF-8 main.cpp/main.h，展开 src 的本地依赖；两个入口通过 TASKBAR_BUILD_LAUNCHER、TASKBAR_BUILD_DLL 宏选择。文件不引用 src，不提交 Git。需要整合模式时显式设置 TASKBAR_BUILD_MODULAR=OFF，例如在 MSVC 开发命令行：

    cmake -S . -B out/build/x64-release -A x64 -DTASKBAR_BUILD_MODULAR=OFF -DBUILD_TESTING=ON
    cmake --build out/build/x64-release --config Release
    ctest --test-dir out/build/x64-release -C Release --output-on-failure

默认 CMake 使用 src。整合模式在生成文件缺失时明确报错，不隐式生成。若只需要编译两种产物，可设 BUILD_TESTING=OFF。

## 3. 使用

新版只生成 MosaicTaskbar.exe 与 MosaicTaskbarBridge.dll。升级前保存工作并通过任务管理器手动重启 Windows 资源管理器；不提供卸载或自动重启工具。关闭小组件后也可使用。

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

## 布局与限制

每个任务栏 Grid 通过 ElementCompositionPreview 挂载独立 ContainerVisual。只在宿主 hand-in visual 空闲时挂载，绝不替换外部 Visual 或增加 XAML Children。开始按钮、应用、搜索、小组件、托盘仅作为实际占用区或可选定位参考，不控制显示生命周期。主屏开始按钮消失时，不影响其他任务栏。宿主卸载时释放本地 Visual；原有 IPC 内容及单调时钟起点保留。

每块有任务栏的屏幕独立划区，按物理屏幕从上到下分行，每行从左到右，从 1 编号。以剩余屏幕中最靠上的屏幕为基准，垂直重叠达到较矮屏幕高度一半时视为同行。居中时依次为按钮组左、右两区，居左时只有右区。区域内取扣除控件后最长的连续空间。被占满的区域保留编号。首次挂载等待四次稳定测量，之后直接更新裁剪，长文本只在所选区域内滚动。

居中时左区以 Start 的左边界为终点，未安装或禁用小组件时从任务栏起点寻找可用空间。左侧的其他控件单独扣除。Start 缺失时仍按可测的应用按钮或任务栏中点划分。每个区域独立裁剪和滚动，重复发送会重置动画和普通点阵的配色。

- Normal：DirectWrite TextLayout → Glyph Outline → CompositionPathGeometry → ShapeVisual。保留双行、主题和 upright 竖排；混合方向使用 18 DIP 字格及常见组合字符分组。支持 DirectWrite COLR/CPAL 彩色矢量 Emoji（如 😄），不支持的色彩格式仍使用单色轮廓；小字号 ClearType 不保证与原 TextBlock 完全相同。
- Mosaic：DirectWrite Alpha/彩色字形图层 → Columns + 稀疏颜色点 → CompositionPathGeometry → ShapeVisual。普通文字保持原亮灭采样，每个有墨迹的普通字形在骨架端点中随机着色一个点，闭合字形优先选转折点；COLR/CPAL Emoji（如 😄）按字体调色板逐点选择主色，同色点合并为单个几何/画刷。保留 2×2 物理像素、1px 间隔、滚动及混合 DPI/方向映射。变体选择符、肤色修饰、常见 ZWJ、旗帜序列合并采样；不支持的字体颜色格式仍使用单色，低分辨率不保证保留每个微小细节。
- Direct2D 仅在 src/ui/geometry 中创建和处理与设备无关的路径，不负责绘制；不使用 D3D11、DrawingSurface、纹理或绘图上下文。Composition 在本地裁剪层内移动内容，横向向左，竖向向上。Normal 每秒 24 DIP、Mosaic 每 100ms 一列，不支持动画定位时按同一 epoch 计算位移。
- 编号依据原生任务栏窗口所属屏幕计算。多屏定位不明确时等待归属确认，不将内容转发到其他屏幕。

### 原生首次显示

任务栏所属线程为每条可见任务栏建立禁用输入的子窗口及 DesktopWindowTarget。初始布局读取 Start、任务图标和托盘窗口，结合 UI Automation 的 Start 和按钮边界采样，居中时额外预留对称图标区域。子窗口只覆盖有内容的显示区域，原生控件边界不一定覆盖所有小组件。XAML 就绪后在同一个 Composition 容器内校正区域，观察对象失效时恢复原生布局。创建桌面目标失败时保留原 XAML 挂载路径。

以 Launcher 时间为起点查看同一线程的 `Taskbar desktop displayed=3/3`，同时核对三条不同 HWND 的 `visibleMask=3` 和 `firstRegion=1/3/5`。掩码 1、2 分别代表第一个和第二个区域，3 代表两个均已提交。测试 `taskbar_native_desktop` 使用三个原生父窗口和模拟屏幕坐标，无 RootGrid，验证 2 秒内完成六个区域的绘制提交。真实 Explorer 的窗口层级、交互和上屏耗时需实机复核。

### 同分辨率任务栏

接收线程每 200 ms 枚举本进程的 `Shell_TrayWnd` 与 `Shell_SecondaryTrayWnd`。每个 HWND 保留一份原生状态，按可见任务栏所属屏幕排序。窗口消失时移除状态。XAML RootGrid 负责观察本地控件和可用空间，卸载时释放关联和本地 Composition 资源，保留仍存在的窗口及其编号。不同 UI 线程只共享原生信息和关联标识。

在所属 UI 线程上按 `DesktopWindowXamlSource.Content.XamlRoot` 和 RootGrid 的 XamlRoot 建立关联。通过 `IDesktopWindowXamlSourceNative::get_WindowHandle` 获取 Island 窗口，再通过 `GetAncestor(GA_ROOT)` 核对本进程的任务栏 HWND。直接关联成功时日志显示 `match=island-hwnd`，`island` 为子窗口句柄。若已知顶层 HWND 尚未进入快照，等待下一次枚举。

冷启动会扫描诊断根、上层视觉树和可用的窗口内容，单次扫描收集多个独立宿主。首轮重试间隔 50ms，后续逐步退避。若 Explorer 尚未公开任务栏视觉树，仍需等待后续通知。日志中的 `hosts` 为该次扫描发现的宿主数量。

冷启动时，任务栏所属的 UI 线程独立查询未绑定的原生窗口。程序尝试从 ContentBridge 的 `OBJID_NATIVEOM` 获取 DesktopWindowXamlSource，也会检查诊断事件已登记的来源。只有核实 Island 句柄属于该 Bridge、顶层窗口一致且 Content 可用时才扫描对应的树。日志中 `Taskbar reverse` 的 `content=1` 表示反查到了内容，`nativeModel=0x00000000` 表示本次原生对象查询成功。Explorer 不保证提供该接口，未提供时仍使用诊断树及下述定位机制。

三屏冷启动目标为 2 秒内显示全部六个非空区域。真实验证从 Launcher 启动计时，检查三条不同 HWND 的 `shown=1` 记录及 `displayed=3/3`。后者统计每条任务栏至少一个可见区域，`runtimeMs` 从 DLL 运行时创建时算起。CI 的 `taskbar_cold_three_bridges` 使用三个真实 XAML Island 和测试窗口提供的原生对象，在宿主就绪后计时，包含反查、四次稳定采样及六个区域的绘制提交。该测试不含 Explorer 连接、真实桌面诊断回调延迟或屏幕呈现时间。

原生快照同步读取 Start 子窗口与 DesktopWindowContentBridge。仅在 Island 窗口的父链命中该 Bridge 时使用 `bridge-hwnd`，同尺寸的 Bridge 矩形本身不用于分配。缺少直接关联时先用 Start 子窗口矩形匹配（`start-hwnd`，允许 2px 偏差）。若同尺寸候选的 Start 位置相同，保留歧义。与本地布局或其缩放值一致的 AutomationPeer 矩形计入 `localPeers`，不参与物理坐标投票。

作为备用路径，后台线程从本进程各任务栏 HWND 查询 UI Automation 的 StartButton 屏幕矩形，按缩放比例与 XAML 内的 Start 边界比较。同尺寸候选必须都有有效观测且仅一处匹配，日志显示 `source=native-start`。查询分批执行，启动时采样，未定位的宿主每次请求最多重试四次。匹配失败仍可使用物理中心、缓存、线程类别和尺寸。

若两个任务栏布局完全相同，可将鼠标在各自的任务栏上缓慢移动。程序仅在 RootGrid 收到鼠标事件时核对命中的窗口、物理坐标和本地坐标，成功后记录 `source=pointer-hwnd`，不点击、不移动鼠标、不记录鼠标轨迹。原生 Island 句柄优先于以上两种方式。日志中的 `Taskbar native` 记录原生窗口层次及 Start 矩形，`Taskbar association` 记录已检查的 Source 数量、根匹配、句柄查询结果和控件坐标。`nativeHr=0x00000001` 在没有匹配根时表示尚未调用句柄接口。

默认关闭排除法。若存在歧义，可在命令开头加入 `--allow-elimination`，允许将唯一尚未绑定且尺寸匹配的窗口用于本次请求。开关不占区域，下一次普通命令自动停用并清除排除法绑定。日志中 `elimination=1` 表示允许排除法，`source=unique-remaining` 表示实际使用了排除法。

```cmd
MosaicTaskbar.exe --allow-elimination "a·g" "z" "v" "h" "dd" "hh"
```

`Taskbar.log` 中的 `match` 记录匹配路径，`source` 保留绑定依据，`hwnd` 记录窗口，`centers` 显示胜出点数和探测点数，`precise` 标明是否获得精确投影。三屏左副屏 1080×1920、中央副屏及右主屏各 1920×1080，左边界为 -3000、-1920、0 时，运行 `MosaicTaskbar.exe "a·g" "z" "v" "h" "dd" "hh"`，居中布局应分别看到 1–2、3–4、5–6 号区。CI 的此项测试使用真实 XAML 宿主和模拟屏幕坐标。

## 实机验收

如果 Explorer 已加载旧版 DLL，请先保存工作并重启一次 Windows 资源管理器，再从新版本所在目录执行测试。DLL 固定在 Explorer 进程中，只有该进程退出才释放映射；无参数清屏不是卸载。

保持小组件关闭，依次运行以下命令，每条运行后等待布局稳定。第一条显示 Normal 双行文字，第二条切换到 Mosaic 点阵。无参数启动会清空显示。

~~~powershell
.\MosaicTaskbar.exe "CPU·25%"
.\MosaicTaskbar.exe "任务栏点阵测试"
Get-Content .\Taskbar.log -Tail 100 | Select-String "Taskbar|HRESULT"
~~~

日志中 `Taskbar primary` 表示主任务栏，`secondary` 表示副屏，`local` 表示尚未确定桌面位置。查看 `mode`、`status`、`origin`、`firstRegion`、`region`、`shown` 和 `range` 核对编号与本地空间。`visible=1` 只表示显示层已完成放置，实际可见性需要目视确认。

1. 关闭小组件后冷启动，分别发送单区和多区内容。再打开小组件，检查重排和点击穿透。
2. 切换居中和靠左，增减图标，展开搜索框，检查图标、托盘和显示层不重叠。
3. 双屏使用不同缩放比例，将副屏放在主屏左侧。发送 `MosaicTaskbar.exe "1" "2" "3" "4"`，确认两个居中任务栏按屏幕顺序显示。重复发送、拔插副屏、切换横竖方向并检查编号和端点颜色。

~~~powershell
.\MosaicTaskbar.exe ("甲乙丙丁壹贰叁肆" * 20)
.\MosaicTaskbar.exe (("区域滚动测试 ABC 123 " * 26) + "·第二行") "独立点阵"
~~~

4. 无参数清屏，确认只隐藏自有 Composition 内容、接收端继续工作。手动重启 Explorer 后重新发送并检查恢复。

## 4. 产物、接口与诊断

本地编译在 out/build/x64-mingw 生成 MosaicTaskbar.exe 和 MosaicTaskbarBridge.dll。CI 成功后上传两者及 SHA256 到 native-taskbar-release。旧构建目录中的历史二进制不属于本次产物，建议首次升级使用干净构建目录。

- Taskbar.log：启动、接入、任务栏区域、模式及错误。
- TaskbarTree.txt：新宿主注册时的有界只读原生控件树快照。
- TaskbarSecurity.log：可选只读安全诊断报告。

    powershell -File scripts\TaskbarSecurityReport.ps1 -Hours 2

无参数运行启动程序只清屏；没有外部卸载消息、卸载 EXE 或自动重启 Explorer 功能。原生宿主卸载时依然释放自己的 Visual，最后一个 Diagnostics site 关闭时仅在内部结束观察者和消息接收端，不尝试 FreeLibrary 已固定的 DLL。

接口文档见 [版本化消息与精灵时间轴](docs/interface.md)。旧版文字消息仍可接收；新版发送端统一使用带版本/类型/长度的封装。直接使用新版发送器前必须手动重启 Explorer 并使用新 DLL，旧接收端不会识别新版封装。Sprite 类型已保留且提供帧矩形、逐帧毫秒时长和循环计算；未实现渲染前拒绝 Sprite 消息，不引入图片解码、纹理或额外依赖。

## 5. 双轨验证

GitHub Actions 分别测试 GCC 和 MSVC 的模块化及整合模式；模块化编译前后断言根目录生成文件不存在，整合模式检查重复生成确定性。测试覆盖文字协议、非法输入、内部 site 生命周期、协议版本和精灵时间轴、原生占用区、分屏选区与端点配色、Composition 宿主和动画、几何与 COM 工厂。旧天气适配器专属测试已随废弃实现删除，等价生命周期与布局测试由 Composition 集成测试承担。失败也生成 test_report.md；全部成功才上传 CI 二进制 artifact。真实 Explorer 视觉测试仍需本地完成。
