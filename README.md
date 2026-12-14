# Weather_Start — Windows 11 原生 XAML 天气文字

唯一业务源码为 **src/**。根目录 main.cpp 和 main.h 是可选生成产物，不再提交 Git。

## 目录

    src/
      diagnostics/   日志、异步队列、XAML 控件树诊断
      interface/     WM_COPYDATA 文本协议与 C++ 发送接口
      launcher/      启动与命令行发送
      ui/            XAML 接入、观察、布局、文字
      unload/        清理协议、生命周期与卸载入口
    scripts/
      build_mingw.bat
      create_main.bat
      create_main.ps1
      WeatherSecurityReport.ps1
    out/build/x64-mingw/    本地 GCC 编译输出（忽略）
    out/deps/cppwinrt/     可选本地编译期头文件（忽略）

## 1. 默认：直接编译 src

    scripts\build_mingw.bat

默认 GCC 路径为 C:\Users\User\Projects\smallTools\x86_64-16.2.0-release-posix-seh-ucrt-rt_v14-rev1\mingw64\bin，可用第一个参数覆盖。只编译 src，输出到 out/build/x64-mingw，不调用 create_main，不生成根目录文件。使用 MinGW Makefiles、g++.exe、windres.exe 和 CTest。

### 缺少 C++/WinRT 头文件

GCC 版本相同不代表头文件相同。独立 MinGW-Builds 工具链可能没有 winrt/base.h。CI 使用 MSYS2 UCRT64 的 mingw-w64-ucrt-x86_64-cppwinrt，并提供 cppwinrt-headers artifact（编译期头文件）。在 PR 的成功 Actions 运行中下载该 artifact，解压到 out/deps/cppwinrt，确认文件 out/deps/cppwinrt/include/winrt/base.h 存在，再运行 build_mingw.bat。也可设置：

    set WEATHER_CPPWINRT_INCLUDE=D:\cppwinrt\include

不必安装 MSYS2 或修改原 GCC 目录；如果独立 MinGW 缺少其他 Windows SDK 接口或导入库，仍需补齐兼容版本。CI 使用 MSYS2 GCC，不代表已测试所有 MinGW-Builds 发行包。无自动联网下载、无 MSVC 回退。

## 2. 可选：生成根目录双文件

    scripts\create_main.bat
    scripts\create_main.bat --check

生成 UTF-8 main.cpp/main.h，展开 src 的本地依赖；三个入口通过 WEATHER_BUILD_LAUNCHER、WEATHER_BUILD_DLL、WEATHER_BUILD_UNLOAD 宏选择。文件不引用 src，不提交 Git。需要整合模式时显式设置 WEATHER_BUILD_MODULAR=OFF，例如在 MSVC 开发命令行：

    cmake -S . -B out/build/x64-release -A x64 -DWEATHER_BUILD_MODULAR=OFF -DBUILD_TESTING=ON
    cmake --build out/build/x64-release --config Release
    ctest --test-dir out/build/x64-release -C Release --output-on-failure

默认 CMake 使用 src。整合模式在生成文件缺失时明确报错，不隐式生成。若只需要编译三种产物，可设 BUILD_TESTING=OFF。

## 3. 外部程序发送文字

可以直接发送文字，不需要预先运行无参数命令。若接收端不存在，启动器执行原有 XAML 接入流程，最多等待 5 秒发现接收端，再发送；已有接收端时不重复接入。无参数命令也等待接收端就绪。

    Weather_Start.exe "CPU 25% Memory 8.2GB" "正常"
    Weather_Start.exe "你好 Windows"

按文字参数数量选择模式：无参数、"" 或 "" "" 均启动并清空附加显示（初次启动无默认文字，已运行时移除自己的显示控件，接收端与 Watcher 保持运行）；一个非空参数为 Mosaic；两个参数为 Normal。两个参数仅一个非空时单行垂直居中："CPU" "" 采用天气主标题样式，"" "CPU" 采用天气副标题样式；两者均保留原水平起点与超宽滚动。三个及以上参数报错；首参数以 -- 开头保留给控制选项（仅 --self-test 有效）。旧 --text、--normal、--mosaic 不再接受。返回 0 表示接收端接受，不代表实际可见；3 表示接入返回成功但 5 秒内没有接收端；4 表示非法文字、拒绝或超时；5 表示接入失败（输出原启动错误码）。无需重复加载 DLL。若旧 DLL 仍固定在 Explorer 中，需手动运行 WeatherXamlUnload.exe --restart-explorer 并确认，再使用新版命令；不会自动重启 Explorer。日志记录接收端就绪、Explorer PID 和启动结果。C++ 程序也可包含 src/interface/text.h，调用 weather_ipc::sendToTaskbar(L"CPU 25%") 保留 P0 单行接口，WST1 空字符串清空显示。

协议：当前会话 Shell_TrayWnd 所属进程中的消息窗口 WeatherStart.Weather.Cleanup.v1，WM_COPYDATA，dwData=0x57535431，UTF-16LE 含 NUL 结尾，最多 512 个 UTF-16 code units（不含结尾）。拒绝控制字符、内嵌 NUL、无效代理对和非法长度。发送超时 2 秒。仅本机窗口消息，遵守 Windows UIPI，不放宽消息过滤；同一完整性级别的本地程序可更新文字，不是身份认证协议。最后一条有效消息覆盖前一条，卸载或 Explorer 重启后恢复空白状态。接收端只更新线程安全的文字状态，UI 线程通过 50ms 定时器更新显示区域与渲染器，天气初始稳定性仍每 250ms 采样。空间不足时仍隐藏，不覆盖原天气卡片。

## 4. 产物、卸载与诊断

本地编译在 out/build/x64-mingw 生成 Weather_Start.exe、WeatherXaml.dll、WeatherXamlUnload.exe。CI 通过后将模块化 GCC 产物及 SHA256 上传到 Actions artifact native-xaml-release，不再提交二进制或创建额外交付目录。

无参数运行 WeatherXamlUnload.exe 移除文字及观察者，关闭消息接收端；DLL 仍固定在 Explorer 中。显式 --restart-explorer 才会确认并尝试通过 Restart Manager 重启，不强制结束进程。只读诊断：

    powershell -File scripts\WeatherSecurityReport.ps1 -Hours 2

日志记录在原路径，诊断不改变 Defender 设置。

## 5. 双轨验证

GitHub Actions 分别测试 GCC 和 MSVC 的模块化及整合模式；模块化编译前后断言根目录生成文件不存在，整合模式检查重复生成确定性。测试覆盖文字协议、非法输入、卸载、XAML 布局和 COM 工厂。失败也生成 test_report.md；全部成功才上传 CI 二进制 artifact。真实 Explorer 视觉测试仍需本地完成。


## 6. 实时显示区域与两种模式

非空 WST1 单行消息沿用原生 TextBlock。Normal 与 Mosaic 共用 src/ui/shared/strip.h。每行使用一个固定裁剪的 Canvas，内部轨道放置首尾两份内容。超宽时由 Windows.UI.Composition 驱动 Translation，普通文字线性移动，点阵按列步进。若合成动画启动失败，使用现有 UI 定时器按同一周期移动轨道。隐藏或卸载时停止，恢复时从头开始。布局观察仍由原定时器负责。

    Weather_Start.exe "Title" "Message"
    Weather_Start.exe "你好 Windows"

非空 Normal/Mosaic 才启用共享 Grid 显示层。以同一 XAML 根坐标记录天气、StartButton 与 panel 原点，每帧检查变化，250ms 计一次样本，连续 4 次在 0.5 DIP 内才启用。原生 RootPanel.Width 扩展方案在真实 Explorer 中未产生预期效果，现已删除。寻找同时包含天气 Button 与 StartButton 的最近上层 Grid（例如 RootGrid），在其中挂载不参与子控件尺寸测量、不可命中测试的自有 Canvas，跨越已有 Grid 行列；不修改任何系统控件宽度、裁剪、行列定义或输入行为。以 Canvas 实际坐标实时计算天气外层 Button 右边缘（0 DIP）至 StartButton 左边缘（0 DIP） 的区域，限制于 Canvas 实际边界及其祖先裁剪；复用原有 TextBlock/Path 渲染器。间距变化或目标消失立即移除扩展层，稳定后重建；无法获得有效外部区域时隐藏 Normal/Mosaic，不回退到 Button 内部；WST1 原生路径不变。清空、WST1、模板重建、卸载移除自有控件。日志 Weather gap overlay 记录稳定样本、原 panel 实际宽度、挂载 Grid 及 Canvas 宽度；Weather display 记录 mount=sharedGrid 或 weatherPanel 及实际显示区域。真实 Explorer 视觉效果仍需验证。

任务栏对齐自适应：StartButton 位于天气右侧时以外层 Button 右边缘为显示起点；位于天气左侧时，递归扫描同一 XAML 根中的已知任务栏按钮类名、名称或 AutomationId，不把普通布局容器当作图标，排除天气及系统托盘整个子树。未识别到有效任务按钮时不猜测间距。左侧使用实际天气背景（包围内容时）或 RootPanel 的左边缘，最后图标右侧不留间隙（0 DIP），天气左侧不留额外间隙（0 DIP）；外层 Button 的透明布局留白不再当作天气内容。Canvas 不参与命中测试，不改变原生点击行为。选择实际可用间距最宽的共同 Grid，包含父链不完整时的有界根扫描；居中仍选择最近共同 Grid。新增、删除、移动及对齐切换重新稳定采样，左侧失败不回退至托盘侧。Weather left geometry 输出候选、排除原因、天气各层坐标和选中边界；Weather left host 输出候选 Grid 实际可用宽度；诊断最多每两秒采集且仅变化时输出。WST1 保持 P0 兼容路径。

普通模式从天气卡片可见 TextBlock 分别采样上、下行的字体、字号、字重、颜色，缺失时按主题使用主/次文字回退。每行独立测量，超宽才以 24 DIP/s 循环滚动，短文字静止。WST2 Normal 仅一个非空字段时，空行不占高度，非空行垂直居中并沿用对应主/副标题字体和颜色；两个非空字段保持双行。所有空白状态移除自己的显示控件，不影响接收端或 Watcher。非空 WST1 单行仍使用 P0 原生 TextBlock，不启用跑马灯。

Mosaic 使用 DirectWrite TextLayout 选择字体，按 Unicode 码点提取字形的 Alpha 覆盖率。三通道取平均，同一条文字内的重复字形只采样一次。普通字形按面积采样，汉字保留方形字面并额外检测横竖细线和相邻笔画间的低覆盖区域。效果依赖系统字体，缺字、复杂连字和彩色 Emoji 不保证正确显示。

任务栏方向由 XAML 根的实测长边确定。左右竖栏按 Y 轴寻找天气按钮与开始按钮或末个任务图标之间的空隙。文字正立，Normal 的两个字段分列显示，Mosaic 逐字向下排列。内容超出长度时从下向上滚动。布局变化时重新测量，空隙不足时隐藏。仍依赖可识别的天气和开始按钮。

Mosaic 按物理像素排列，每点 2×2 px，步距 3 px，字格之间净空 4 px。短边两侧各预留至少 4 px，按完整点阵居中，最多 32 行。48 px 时为 13×13，实际占 38 px，两侧各 5 px。按覆盖率低谷尽量分开相邻笔画，保留斜线细节。每 100 ms 移动一个步距。两份 Path 分别缓存 GeometryGroup，方向、点阵行数、文字或 DPI 改变时重新生成。

新协议 WST2（dwData=0x57535432）：UTF-16 模式码 1=normal、2=mosaic，随后 Title、NUL、Message、NUL；每字段最多 512 UTF-16 单元，mosaic 的 Message 必须为空。C++ 调用 weather_ipc::sendDisplay({weather_ipc::Mode::normal,L"Title",L"Message"})。WST1/WST2 线协议不变，空内容清空显示（不再恢复问候语）。接收成功不等于视觉显示成功。

### P0 控件发现

每个 UI dispatcher 独立记录实际 visual root 与 XamlRoot.Content，取消首次 root 后丢弃普通 Add 的过滤。每 250ms 最多扫描一个待处理根，每根最多 4096 节点、深度 80、6 次退避重试；新的候选或根通知可重新激活。优先匹配原 Taskbar.AugmentedEntryPointButton 类，兼容严格的 ExperienceToggleButtonRootPanel / AugmentedEntryPointContentGrid 直接父子结构。日志 Weather discovery root 包含节点数、候选数、目标数和截断状态，Weather target registered 表示进入布局观察。未修改 P0 原生 TextBlock 定位及原生宽度属性。真实 Explorer 验证仍需本地完成。
