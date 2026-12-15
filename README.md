# Mosaic on Taskbar · Windows 11 任务栏空闲区域显示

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

## 3. 使用

从 Weather_Start 的 49cb5bef 导入，保留三个构建产物的名称。请先卸载旧版显示层，避免两个版本同时绘制。新版使用独立的消息窗口类。关闭小组件后也可使用。

~~~powershell
.\Weather_Start.exe "深圳天气晴朗"
.\Weather_Start.exe "CPU" "25%"
.\Weather_Start.exe
~~~

一个字段使用 Mosaic，两个字段使用 Normal，空内容清除。全局只保存一份内容，由主屏开始按钮控制显示。消息接收成功不保证实际显示。Explorer 重启后需要重新发送。

## 布局与限制

主屏任务栏里的开始按钮控制这条显示带的生命周期。按钮暂时消失时隐藏显示，保留消息和滚动起始时间，重新发现后自动恢复。天气只作为可选的占用区域。开始按钮内部不插入文字，也不修改原生按钮的尺寸、样式或命中区域。

按虚拟桌面的显示器左边界升序排列，横坐标相同时按上边界排列，允许负坐标。任务栏从各自可用 Grid 范围中减去开始、搜索、任务图标、小组件、托盘和日期时间等实际占用的区间，再按物理像素向内取整。连续四次测量稳定后，所有可绘制区间依次接入同一条显示带。移除屏幕、重排图标、切换主屏或对齐方式都会触发重算。

每个 XAML 根只操作自己的不可点击 Canvas。它承载裁剪区域，避免内部文字改变原生 Grid 的布局。跨线程只交换坐标、长度和时间信息。内容从最左侧空闲区开始，跨过图标后继续，区间边缘可能截断同一个字。每行内容超过全局容量时才滚动。横向从右往左，竖向文字保持正立、自下向上。取消了 `--monitor` 和单屏消息协议。

- Normal 用 TextBlock 排版，按 DIP 计算每段偏移。横竖任务栏同时存在时，使用 DirectWrite 字形簇和等长 18 DIP 单元，避免两种方向的文字周期不同。
- Mosaic 保留 DirectWrite 采样、2×2 物理像素灯点和 1px 间距。每段只接纳完整灯点。不同点阵行数或横竖混排时，按各屏实际高度分别采样，使用等宽字格和同一字形进度。分段处按整列取整。
- 同一消息共用单调时钟起点。Composition 从对应进度开始播放，不支持定位动画时使用同一时间基准计算位移。不同刷新率下可能存在帧间误差。

单任务栏可使用本地坐标。多任务栏无法定位屏幕时，暂不加入未定位的区域，继续重试。若主屏无法确认，等待主屏开始按钮。独立托盘无法测到矩形时可能无法完整排除。Explorer 进程退出后需重新发送内容。

## 实机验收

如果 Explorer 已加载旧版 DLL，请先保存工作并重启一次 Windows 资源管理器，再从新版本所在目录执行测试。单独卸载显示层不会替换已固定在进程中的 DLL。

保持小组件关闭，依次运行以下命令，每条运行后等待布局稳定。第一条显示 Normal 双行文字，第二条切换到 Mosaic 点阵。无参数启动会清空显示。

~~~powershell
.\Weather_Start.exe "CPU" "25%"
.\Weather_Start.exe "任务栏点阵测试"
Get-Content .\WeatherXaml.log -Tail 100 | Select-String "Taskbar|HRESULT"
~~~

日志中 `Taskbar primary` 表示主任务栏，`secondary` 表示副屏，`local` 表示尚未确定桌面位置。查看 `status`、`origin`、`totalDip`、`range`、`offset` 和 `dotOffset` 核对每段的物理位置及逻辑偏移。`visible=1` 只表示显示层已完成放置，实际可见性需要目视确认。

1. 关闭小组件后冷启动，分别发送单字段、双字段内容。再打开小组件，检查重排和点击穿透。
2. 切换居中和靠左，增减图标，展开搜索框，检查图标、托盘和显示层不重叠。
3. 双屏使用不同缩放比例，将副屏放在主屏左侧。确认短句只出现一次。发送长句后检查跨区接续，再改变主屏、拔插副屏、切换横竖方向，确认不需要重发内容。

~~~powershell
.\Weather_Start.exe ("甲乙丙丁壹贰叁肆" * 20)
.\Weather_Start.exe ("跨屏滚动测试 ABC 123 " * 26) "第二行"
~~~

4. 运行卸载工具，确认只清理自有控件。重启 Explorer 后重新发送并检查恢复。

## 4. 产物、卸载与诊断

本地编译在 out/build/x64-mingw 生成 Weather_Start.exe、WeatherXaml.dll、WeatherXamlUnload.exe。CI 通过后将模块化 GCC 产物及 SHA256 上传到 Actions artifact native-xaml-release，不再提交二进制或创建额外交付目录。

无参数运行 WeatherXamlUnload.exe 移除文字及观察者，关闭消息接收端；DLL 仍固定在 Explorer 中。显式 --restart-explorer 才会确认并尝试通过 Restart Manager 重启，不强制结束进程。只读诊断：

    powershell -File scripts\WeatherSecurityReport.ps1 -Hours 2

日志记录在原路径，诊断不改变 Defender 设置。

## 5. 双轨验证

GitHub Actions 分别测试 GCC 和 MSVC 的模块化及整合模式；模块化编译前后断言根目录生成文件不存在，整合模式检查重复生成确定性。测试覆盖文字协议、非法输入、卸载、XAML 布局和 COM 工厂。失败也生成 test_report.md；全部成功才上传 CI 二进制 artifact。真实 Explorer 视觉测试仍需本地完成。
