# 全 Composition 迁移验收计划

每一级只在上一级 Actions 和对应源码的 test_report.md 均成功后启用。真实 Explorer 视觉验收独立记录。

- P0: 独立 ContainerVisual 宿主、所有权检查、重复挂载、尺寸更新、外部替换和幂等卸载。此阶段不切换现有显示路径。
- P1: Mosaic Columns -> Composition Geometry -> ShapeVisual；保留物理像素和采样规则。
- P2: Normal DirectWrite TextLayout -> Direct2D -> CompositionDrawingSurface -> SpriteVisual；字体回退、双行、主题、DPI、设备重建。
- P3: 统一裁剪、逻辑偏移和动画 epoch；多屏、横竖任务栏、重排及隐藏恢复。
- P4: 生产链路切换为 Taskbar 生命周期；删除 Canvas、TextBlock/Path 显示路径及仅服务旧实现的代码；保留 DLL、IPC、CLI 和原生控件只读空间测量。

安全规则：不覆盖宿主已有的 hand-in Visual，不修改原生布局或按钮。若没有安全挂载位置则记录并重试。不同 Dispatcher/Compositor 之间只共享纯数据。每一级测试包含 MSVC/MinGW 模块化和生成版 CTest，不以测试环境代替 Explorer 实机验收。

P1 实现：抽离共享 Raster 缓存，新增合并灯点的 D2D PathGeometry 与 Composition ShapeVisual。每个文字轨道使用一个形状；覆盖 100/125/150/200% 缩放、竖排、几何面积、跨工厂复制、缓存、挂载与清理。此阶段先在独立 Composition 宿主验收，P3 统一动画及 P4 切换生产链路之前保留旧路径。
