# 任务栏显示架构

1. GUI 入口启用逐显示器 DPI 感知，解析完整的 Unicode 命令行。会话内首个实例拥有消息窗口，后续实例只提交请求。无需键鼠钩子。
2. 常驻 STA 线程创建 DispatcherQueue、Compositor 和消息窗口。窗口过程校验并替换快照，消息循环在同步请求返回后处理显示。定时检查原生布局和已失效的子窗口。
3. 每个原生任务栏 HWND 负责一个显示区域组。按物理坐标分配编号，进程和线程身份用于校验父窗口。创建时直接指定父 HWND 和 WS_CHILD，只在新子窗口上设置样式及区域。新窗口属于本 EXE，使用自己的 DesktopWindowTarget。
4. 独立 MTA 线程通过 UI Automation 缓存控件边界。仅传递物理矩形和宿主身份，过期数据不参与精修。布局变化沿用当前请求的动画起点和字形缓存。
5. Mosaic 采样和 Normal 字形轮廓由 DirectWrite 提供。Direct2D 只处理路径几何，Composition 负责显示、裁剪和滚动。
6. 清屏时销毁子窗口并继续接收。退出时关闭消息接收、释放子窗口和 Composition 对象、停止测量并排空 DispatcherQueue。

跨进程父子窗口会受宿主线程响应、DPI 和 Windows 版本影响。程序不写入 Explorer 内存，不替换原窗口过程，也不创建桌面悬浮窗作为备用方案。宿主暂时失效时按原请求重新发现并创建子窗口。

## 参考

- [CreateWindowExW](https://learn.microsoft.com/windows/win32/api/winuser/nf-winuser-createwindowexw)
- [CreateDispatcherQueueController](https://learn.microsoft.com/windows/win32/api/dispatcherqueue/nf-dispatcherqueue-createdispatcherqueuecontroller)
- [UI Automation 线程模型](https://learn.microsoft.com/windows/win32/winauto/uiauto-threading)
