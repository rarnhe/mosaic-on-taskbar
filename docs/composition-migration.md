# Composition 架构与迁移约束

- Bridge：Explorer Diagnostics 接入与各原生宿主生命周期；不渲染。
- Watcher/Taskbar：只读控件测量、空闲区间、DPI 与全局显示带。
- Geometry：DirectWrite 字形轮廓、点阵路径及 Direct2D 的 device-independent geometry。
- Composition：ContainerVisual、ShapeVisual、固定裁剪、全局偏移、动画及主题画刷。

Normal 使用 DirectWrite Glyph Outline，支持 COLR/CPAL 矢量颜色图层；Mosaic 使用 DirectWrite Alpha 采样和物理灯点路径。禁用任何 Direct2D 绘图设备、DrawingSurface、D3D11 和旧原生 XAML 渲染控件。正常横排保留 DirectWrite 完整 shaping；混合方向使用 18 DIP 字格，常见字符组并非完整 UAX #29。

首挂载连续四次稳定测量，随后即时裁剪。共享内容 epoch、滚动副本和几何缓存，临时空闲区消失后恢复，不依赖 StartButton 或小组件生命周期。

DLL 固定在 Explorer 中，不提供外部卸载接口；原生 host/site 结束时仍需要解除本项目自身事件订阅、Visual 和接收端资源。升级手动重启 Explorer。生产代码与脚本使用 Taskbar 产品名称；Windows SDK 的实际 XAML API、类型、系统 DLL 名称保留原名。

接口扩展参见 [interface.md](interface.md)。自动化验证覆盖模块化及生成源码的 MSVC/GCC 构建、CTest、产物哈希、安全诊断和结构边界。真实 Explorer 视觉验证需本地执行。
