# Composition 架构与迁移约束

- Bridge：Explorer Diagnostics 接入与各原生宿主生命周期；不渲染。
- Watcher/Taskbar：只读控件测量、空闲区间、DPI 与全局显示带。
- Geometry：DirectWrite 字形轮廓、点阵路径及 Direct2D 的 device-independent geometry。
- Composition：ContainerVisual、ShapeVisual、固定裁剪、全局偏移、动画及主题画刷。

Normal 使用 DirectWrite Glyph Outline，支持 COLR/CPAL 矢量颜色图层；Mosaic 使用 DirectWrite Alpha 采样和物理灯点路径。禁用任何 Direct2D 绘图设备、DrawingSurface、D3D11 和旧原生 XAML 渲染控件。正常横排保留 DirectWrite 完整 shaping；混合方向使用 18 DIP 字格，常见字符组并非完整 UAX #29。

首挂载连续四次稳定测量，随后即时裁剪。共享内容 epoch、滚动副本和几何缓存，临时空闲区消失后恢复，不依赖 StartButton 或小组件生命周期。

DLL 固定在 Explorer 中，不提供外部卸载接口；原生 host/site 结束时仍需要解除本项目自身事件订阅、Visual 和接收端资源。升级手动重启 Explorer。生产代码与脚本使用 Taskbar 产品名称；Windows SDK 的实际 XAML API、类型、系统 DLL 名称保留原名。

接口扩展参见 [interface.md](interface.md)。自动化验证覆盖模块化及生成源码的 MSVC/GCC 构建、CTest、产物哈希、安全诊断和结构边界。真实 Explorer 视觉验证需本地执行。

## Mosaic 彩色 Emoji

DirectWrite 的 TranslateColorGlyphRun 提供 COLR/CPAL 色层与前景色标记；每层仍使用原有 GlyphRunAnalysis 的 Alpha 覆盖率采样，不使用 Direct2D 绘图设备。重叠色层按透明度计算可见覆盖率，点内按可见贡献选择原调色板的主色；保持点的二值亮灭，黑色与默认前景分开。最终保留 Columns 位掩码，仅为彩色点额外记录 along/cross/ARGB。横竖、方格缩放及跨屏映射同步变换点位置；按颜色分组为互不重叠的路径，普通文字继续使用单个前景画刷，滚动副本共享几何与画刷。不新增图片、纹理、渲染设备或第三方依赖。测试覆盖真实系统 Emoji 调色板、重叠图层、颜色边界、方向/DPI、形状缓存和副本。仅支持可枚举的矢量色层；不承诺完整 Unicode 字素分段或高分辨率彩色字形外观。
