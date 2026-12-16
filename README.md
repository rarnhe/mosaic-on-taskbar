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
        taskbar/     空间计算与全局显示带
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
.\MosaicTaskbar.exe "CPU" "25%"
.\MosaicTaskbar.exe
~~~

一个字段使用 Mosaic，两个字段使用 Normal，空内容清除。全局只保存一份内容，由各自原生任务栏宿主独立管理显示生命周期。消息接收成功不保证实际显示。Explorer 重启后需要重新发送。

## 布局与限制

每个任务栏 Grid 通过 ElementCompositionPreview 挂载独立 ContainerVisual。只在宿主 hand-in visual 空闲时挂载，绝不替换外部 Visual 或增加 XAML Children。开始按钮、应用、搜索、小组件、托盘仅作为实际占用区或可选定位参考，不控制显示生命周期。主屏开始按钮消失时，不影响其他任务栏。宿主卸载时释放本地 Visual；原有 IPC 内容及单调时钟起点保留。

按虚拟桌面显示器左边界、上边界依次排列空闲区，允许负坐标。首次安全挂载需要连续四次稳定测量，之后应用开关、居中/左对齐切换或间隙尺寸变化直接更新裁剪和逻辑偏移，不再全屏隐藏等待稳定。若布局暂不可测或空闲区完全被占据，则隐藏并保留几何缓存，恢复时按原时间起点继续。

- Normal：DirectWrite TextLayout → Glyph Outline → CompositionPathGeometry → ShapeVisual。保留双行、主题和 upright 竖排；混合方向使用 18 DIP 字格及常见组合字符分组。支持 DirectWrite COLR/CPAL 彩色矢量 Emoji（如 😄），不支持的色彩格式仍使用单色轮廓；小字号 ClearType 不保证与原 TextBlock 完全相同。
- Mosaic：DirectWrite Alpha/彩色字形图层 → Columns + 稀疏颜色点 → CompositionPathGeometry → ShapeVisual。普通文字沿用原亮灭采样；COLR/CPAL Emoji（如 😄）按字体调色板逐点选择主色，同色点合并为单个几何/画刷。保留 2×2 物理像素、1px 间隔、滚动及混合 DPI/方向映射。变体选择符、肤色修饰、常见 ZWJ、旗帜序列合并采样；不支持的字体颜色格式仍使用单色，低分辨率不保证保留每个微小细节。
- Direct2D 仅在 src/ui/geometry 中创建和处理与设备无关的路径，不负责绘制；不使用 D3D11、DrawingSurface、纹理或绘图上下文。Composition 的固定裁剪、全局偏移和动画位移分别位于独立 Visual，横向向左，竖向向上。Normal 每秒 24 DIP、Mosaic 每 100ms 一列（混合字格保持同一进度），不支持动画定位时按同一 epoch 计算位移。
- 单任务栏允许安全的本地坐标；多任务栏未定位时暂不加入显示带，不猜测物理位置。真实屏幕间同步可能有刷新率误差，Explorer 重启后仍需重新发送内容。

## 实机验收

如果 Explorer 已加载旧版 DLL，请先保存工作并重启一次 Windows 资源管理器，再从新版本所在目录执行测试。DLL 固定在 Explorer 进程中，只有该进程退出才释放映射；无参数清屏不是卸载。

保持小组件关闭，依次运行以下命令，每条运行后等待布局稳定。第一条显示 Normal 双行文字，第二条切换到 Mosaic 点阵。无参数启动会清空显示。

~~~powershell
.\MosaicTaskbar.exe "CPU" "25%"
.\MosaicTaskbar.exe "任务栏点阵测试"
Get-Content .\Taskbar.log -Tail 100 | Select-String "Taskbar|HRESULT"
~~~

日志中 `Taskbar primary` 表示主任务栏，`secondary` 表示副屏，`local` 表示尚未确定桌面位置。查看 `mode`、`status`、`origin`、`totalDip`、`range`、`offset` 和 `dotOffset` 核对每段的物理位置及逻辑偏移。`visible=1` 只表示显示层已完成放置，实际可见性需要目视确认。

1. 关闭小组件后冷启动，分别发送单字段、双字段内容。再打开小组件，检查重排和点击穿透。
2. 切换居中和靠左，增减图标，展开搜索框，检查图标、托盘和显示层不重叠。
3. 双屏使用不同缩放比例，将副屏放在主屏左侧。确认短句只出现一次。发送长句后检查跨区接续，再改变主屏、拔插副屏、切换横竖方向，确认不需要重发内容。

~~~powershell
.\MosaicTaskbar.exe ("甲乙丙丁壹贰叁肆" * 20)
.\MosaicTaskbar.exe ("跨屏滚动测试 ABC 123 " * 26) "第二行"
~~~

4. 无参数清屏，确认只移除自有 Composition Visual、接收端继续工作。手动重启 Explorer 后重新发送并检查恢复。

## 4. 产物、接口与诊断

本地编译在 out/build/x64-mingw 生成 MosaicTaskbar.exe 和 MosaicTaskbarBridge.dll。CI 成功后上传两者及 SHA256 到 native-taskbar-release。旧构建目录中的历史二进制不属于本次产物，建议首次升级使用干净构建目录。

- Taskbar.log：启动、接入、任务栏区域、模式及错误。
- TaskbarTree.txt：新宿主注册时的有界只读原生控件树快照。
- TaskbarSecurity.log：可选只读安全诊断报告。

    powershell -File scripts\TaskbarSecurityReport.ps1 -Hours 2

无参数运行启动程序只清屏；没有外部卸载消息、卸载 EXE 或自动重启 Explorer 功能。原生宿主卸载时依然释放自己的 Visual，最后一个 Diagnostics site 关闭时仅在内部结束观察者和消息接收端，不尝试 FreeLibrary 已固定的 DLL。

接口文档见 [版本化消息与精灵时间轴](docs/interface.md)。旧版文字消息仍可接收；新版发送端统一使用带版本/类型/长度的封装。直接使用新版发送器前必须手动重启 Explorer 并使用新 DLL，旧接收端不会识别新版封装。Sprite 类型已保留且提供帧矩形、逐帧毫秒时长和循环计算；未实现渲染前拒绝 Sprite 消息，不引入图片解码、纹理或额外依赖。

## 5. 双轨验证

GitHub Actions 分别测试 GCC 和 MSVC 的模块化及整合模式；模块化编译前后断言根目录生成文件不存在，整合模式检查重复生成确定性。测试覆盖文字协议、非法输入、内部 site 生命周期、协议版本和精灵时间轴、原生占用区、跨屏布局、Composition 宿主和动画、几何与 COM 工厂。旧天气适配器专属测试已随废弃实现删除，等价生命周期与布局测试由 Composition 集成测试承担。失败也生成 test_report.md；全部成功才上传 CI 二进制 artifact。真实 Explorer 视觉测试仍需本地完成。
