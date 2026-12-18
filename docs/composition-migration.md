# 任务栏显示架构

- `bridge` 负责 Explorer 接入、接收请求和线程清理。所属 UI 线程启动桌面目标，后台线程读取 UI Automation，只传递窗口标识和物理矩形。
- `taskbar` 按原生窗口和屏幕位置编号。任务栏存在时即可建立独立的子窗口，首帧从原生边界估算空闲区。任务栏消失则释放对应目标。
- `watcher` 只读观察 XAML。通过 Island 窗口祖先、Start 边界等证据关联窗口。每个窗口只接受一个有效观察者。相同尺寸和相同 Start 位置无法区分时不猜测。观察者卸载后恢复原生测量。
- `composition` 使用 DesktopWindowTarget 和 ContainerVisual 显示每个区域。窗口裁剪与区域同步更新。精修布局沿用当前请求的动画起点和字形缓存。
- `mosaic` 采样字形与颜色，`geometry` 封装 Direct2D 路径几何。所有可见内容由 Composition 绘制。

验证时分别检查原生三屏首帧、只读 XAML 布局、窗口归属和 Composition 裁剪。自动测试不接入真实 Explorer。
