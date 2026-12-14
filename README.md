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
.\Weather_Start.exe --monitor 2 "第二块屏幕"
.\Weather_Start.exe --monitor 1 "标题" "内容"
.\Weather_Start.exe --monitor 2
.\Weather_Start.exe
~~~

一个字段使用 Mosaic，两个字段使用 Normal，空内容清除。N 取系统设备名 DISPLAYN 的数字部分。指定显示器时仅更新该屏，未指定时同步所有屏幕并清空单屏覆盖。可用 WeatherXaml.log 中的 DISPLAY 编号核对。消息接收成功不保证实际显示。Explorer 重启后需要重新发送。

## 布局与限制

从任务栏框架、图标列表或开始按钮定位共享 Grid。启动时若只发现托盘，继续等待图标列表。只要测量到开始按钮或任务按钮，就可以计算空间，无需天气控件或开始按钮的特定自动化 ID。每条任务栏独立扫描语义按钮、可点击控件、可选的小组件和托盘。先将矩形投影到任务栏长轴，再裁剪、排序、合并，计算全部剩余区间。最长区间稳定四次后显示，等长优先起点较小者。空间变化时先隐藏再重测。只修改自有不可命中的 Canvas 和子控件，保留祖先裁剪。

默认在 Grid 自身坐标中布局，用开始按钮或任务按钮的屏幕坐标关联主、副任务栏 HWND。独立 XAML 根的托盘和原生托盘窗口通过屏幕矩形参与计算。跨线程仅共享限时有效的数字矩形。无法唯一匹配窗口时，仍显示发给所有屏幕的内容，并避开尺寸匹配的候选任务栏上已测到的托盘范围。此时不会猜测 `--monitor` 的屏幕编号。Explorer 的内部类名可能随系统版本或第三方任务栏变化，独立托盘未提供可识别矩形时可能无法完整排除。未验证真实 Explorer 多屏效果。

Normal 使用主题颜色和独立 TextBlock。Mosaic 保留 DirectWrite、2×2 物理像素灯点和 1px 间距。竖向任务栏正立排列、自下向上滚动。

## 实机验收

如果 Explorer 已加载旧版 DLL，请先保存工作并重启一次 Windows 资源管理器，再从新版本所在目录执行测试。单独卸载显示层不会替换已固定在进程中的 DLL。

保持小组件关闭，依次运行以下命令，每条运行后等待布局稳定。第一条显示 Normal 双行文字，第二条切换到 Mosaic 点阵。无参数启动会清空显示。

~~~powershell
.\Weather_Start.exe "CPU" "25%"
.\Weather_Start.exe "任务栏点阵测试"
Get-Content .\WeatherXaml.log -Tail 100 | Select-String "Taskbar|HRESULT"
~~~

日志中 `Taskbar local` 表示使用本地 XAML 坐标，`Taskbar DISPLAYN` 表示已匹配屏幕。查看 `status`、`gaps` 和 `range` 定位布局问题。`visible=1` 只表示显示层已完成放置，实际可见性需要目视确认。

1. 关闭小组件后冷启动，分别发送单字段、双字段内容。再打开小组件，检查重排和点击穿透。
2. 切换居中和靠左，增减图标，展开搜索框，检查图标、托盘和显示层不重叠。
3. 双屏使用不同缩放比例，给每屏发送不同内容，测试拔插副屏及横竖切换。
4. 运行卸载工具，确认只清理自有控件。重启 Explorer 后重新发送并检查恢复。

## 4. 产物、卸载与诊断

本地编译在 out/build/x64-mingw 生成 Weather_Start.exe、WeatherXaml.dll、WeatherXamlUnload.exe。CI 通过后将模块化 GCC 产物及 SHA256 上传到 Actions artifact native-xaml-release，不再提交二进制或创建额外交付目录。

无参数运行 WeatherXamlUnload.exe 移除文字及观察者，关闭消息接收端；DLL 仍固定在 Explorer 中。显式 --restart-explorer 才会确认并尝试通过 Restart Manager 重启，不强制结束进程。只读诊断：

    powershell -File scripts\WeatherSecurityReport.ps1 -Hours 2

日志记录在原路径，诊断不改变 Defender 设置。

## 5. 双轨验证

GitHub Actions 分别测试 GCC 和 MSVC 的模块化及整合模式；模块化编译前后断言根目录生成文件不存在，整合模式检查重复生成确定性。测试覆盖文字协议、非法输入、卸载、XAML 布局和 COM 工厂。失败也生成 test_report.md；全部成功才上传 CI 二进制 artifact。真实 Explorer 视觉测试仍需本地完成。
