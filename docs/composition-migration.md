# 全 Composition 迁移验收计划

每一级只在上一级 Actions 和对应源码的 test_report.md 均成功后启用。真实 Explorer 视觉验收独立记录。

- P0: 独立 ContainerVisual 宿主、所有权检查、重复挂载、尺寸更新、外部替换和幂等卸载。此阶段不切换现有显示路径。
- P1: Mosaic Columns -> Composition Geometry -> ShapeVisual；保留物理像素和采样规则。
- P2: Normal DirectWrite TextLayout -> Glyph Outline -> CompositionPathGeometry -> ShapeVisual；字体回退、双行、主题、矢量 DPI 缩放。
- P3: 统一裁剪、逻辑偏移和动画 epoch；多屏、横竖任务栏、重排及隐藏恢复。
- P4: 生产链路切换为 Taskbar 生命周期；删除 Canvas、TextBlock/Path 显示路径及仅服务旧实现的代码；保留 DLL、IPC、CLI 和原生控件只读空间测量。

安全规则：不覆盖宿主已有的 hand-in Visual，不修改原生布局或按钮。若没有安全挂载位置则记录并重试。不同 Dispatcher/Compositor 之间只共享纯数据。每一级测试包含 MSVC/MinGW 模块化和生成版 CTest，不以测试环境代替 Explorer 实机验收。

P1 实现：抽离共享 Raster 缓存，新增合并灯点的 D2D PathGeometry 与 Composition ShapeVisual。每个文字轨道使用一个形状；覆盖 100/125/150/200% 缩放、竖排、几何面积、跨工厂复制、缓存、挂载与清理。此阶段先在独立 Composition 宿主验收，P3 统一动画及 P4 切换生产链路之前保留旧路径。

P2（矢量方案）：从 P1 0175ff2 重新实施，删除原像素绘制 P2 的全部提交。Normal 直接通过 IDWriteTextLayout::Draw / IDWriteFontFace::GetGlyphRunOutline 取得曲线，不使用 D3D11、Direct2D 绘图上下文、DrawingSurface、纹理或图形设备恢复。与 Mosaic 共用 geometry.h 的路径对象和 Composition 几何桥接（保留 P1 的 d2d1 系统库，仅用于路径几何，不负责绘制）。普通横排保留完整 DirectWrite shaping；竖排及混合方向在 DirectWrite 簇基础上合并常见组合音标、代理对、变体选择符、ZWJ、区域指示符等，非完整 UAX #29。颜色仅为轮廓填充，不保证彩色/位图 Emoji；小字号矢量轮廓不保留 ClearType hinting，真实 Explorer 清晰度待视觉验证。两行独立 ShapeVisual，重复副本共享几何与画刷。P2 在独立 Composition 宿主验证，P3/P4 才切换运行链路并清除旧 XAML 控件。

P3：D2D 原生路径限定在 src/ui/geometry/，CTest 静态检查禁止生产源码引用图形设备、绘制上下文及 DrawingSurface。Composition Track 分离固定裁剪、显示带逻辑偏移与动画位移，统一使用内容 epoch，保留 24 DIP/s 文字滚动、100ms 点阵步进及混合 DPI/方向映射。CompositionState 初次挂载稳定后即时重裁剪，临时无间隙时保留缓存与时间相位；独立 XAML Island 验证跨屏、缩放及横竖恢复。P4 再切换生产 TaskbarWatch 和删除旧实现。

P4：TaskbarState 使用 P3 Composition 渲染链路作为唯一生产路径，移除 Canvas、旧 Normal/Mosaic 渲染器、天气 peer/overlay、主屏 StartButton Session 和旧天气布局策略。TaskbarFrame/Repeater 的结构证据允许没有开始按钮及任务图标时安全挂载；按钮仍用于占用区减法及可选物理坐标定位。旧天气依附语义测试被移除，保留 IPC/卸载/COM 测试并增加真实 XAML Island 的无 Start 冷启动、晚到、全部按钮消失、完全遮挡恢复、宿主替换、纵向布局、原生占用、托盘投影、几何隔离和随机区间补集测试。实际 Explorer 点击穿透和多屏视觉仍需实机确认。

P4 Emoji 修正：原生产 TextBlock 自动处理彩色字形；单色 GetGlyphRunOutline 不会自动返回 COLR/CPAL 调色板图层。Normal 使用 DirectWrite IDWriteFactory2::TranslateColorGlyphRun 枚举矢量色层，按顺序转换成 CompositionSpriteShape，主题只修改前景色，副本共享原有几何与画刷。不支持矢量颜色的字体仍走单色轮廓，不进入 Mosaic、不新增像素绘图。测试覆盖 😄 在普通/混合/竖向、颜色图层实际非空、原件副本共享、Normal/Mosaic 互斥及切换恢复。任务栏日志新增 mode=normal/mosaic。
