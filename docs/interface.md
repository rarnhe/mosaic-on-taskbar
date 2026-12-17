# Taskbar IPC 与精灵动画扩展

继续使用 Windows 原生 WM_COPYDATA（Microsoft 文档：https://learn.microsoft.com/windows/win32/dataxchg/wm-copydata），不引入网络服务、JSON 依赖或指针跨进程传输。窗口类沿用 MosaicOnTaskbar.Display.v1，以便新版接收端接受旧发送器的两种历史文字消息。升级 DLL 仍须先手动重启 Explorer。

## 新消息格式

COPYDATASTRUCT.dwData = 0x3242544D（MTB2）；cbData 为整个字节数组长度，lpData 指向同步发送缓冲。固定 8 字节头部，小端序，无结构体填充。

| 偏移 | 类型 | 含义 |
|---|---|---|
| 0 | uint16 | 版本，当前为 1 |
| 2 | uint16 | 类型：0 Clear、1 Normal、2 Mosaic、3 Sprite（保留） |
| 4 | uint32 | 头部之后的载荷字节数 |
| 8 | bytes | 类型专用载荷 |

Clear 载荷为空。Normal/Mosaic 载荷依次为 title 和 message，每个字段由 uint16 UTF-16 单元数及对应 UTF-16LE 单元组成，无结尾 NUL。每字段最多 512 单元；禁止控制字符、非法代理对、Mosaic 非空 message。未知类型/版本、超长、截断、长度不符全部拒绝，现有内容与 epoch 不变。每次成功接收都更新 request 和 epoch，包括重复文本。旧单条消息及直接 MTB2 消息只显示在第一个位置，并清空其他位置。

## 按位置批量显示

启动器通过一次 WM_COPYDATA 发送 MTS1（dwData 为 0x3153544D）。小端序 uint32 参数个数，随后逐个写入 uint32 包长度和完整的 MTB2 文字包或 Clear 包。第 N 个包对应第 N 个区域。Clear 只清除当前位置。最多 32768 项，总长度不超过 1 MiB。接收端验证全部内容成功后才替换当前快照，截断、错误长度和多余字节都会使整批失败。无参数或全部为空时直接发送 MTB2 Clear 清屏。

每个命令行参数用第一个 `·` 分隔 Normal 标题和正文，允许其中一行为空。无分隔符时使用 Mosaic。空参数保留位置，未提供和不可用的区域不绘制。各区域独立管理滚动、裁剪与颜色，屏幕顺序按原生任务栏所在显示器确定。

## Sprite：为未来保留类型，不接受尚未实现的载荷

参考 [Aseprite Sprite Sheet](https://aseprite.org/docs/sprite-sheet/) 和 [逐帧 duration](https://www.aseprite.org/api/frame)：一张图集由多个矩形帧组成，每一帧有独立持续时间。Aseprite 是资源制作工具/格式惯例，不是本项目依赖，也不声称当前能直接导入其 JSON。

`src/interface/sprite.h` 已提供与渲染无关的 C++ SpriteFrame、SpriteClip：
- 图集宽高；帧矩形 x/y/width/height，物理像素。
- durationMs（毫秒），loop，按 elapsedMs 选择帧。
- 校验图集尺寸、矩形边界、帧数、时长；64 位累计时长，支持非循环停在最后一帧。

例如 `SpriteClip{64,16,true,{{0,0,16,16,100},{16,0,16,16,250},{32,0,16,16,50}}}`。每 400ms 一个周期，前 100ms 第一帧，之后 250ms 第二帧，最后 50ms 第三帧。未来可由统一的内容 epoch 驱动，而不是每个屏幕各自计时。

后续设计 Sprite 载荷应有明确资源 ID、图集大小、帧表、循环策略，先做完整验证再接入 Composition。当前不读取用户指定资源、不加载图片、不传输图集、不创建 SpriteVisual 或纹理；类型 3 在协议层返回拒绝。不要把数据模型当成已交付动画显示功能。若未来需要位图精灵，应单独评估系统 Composition 原生图像资源路径，继续遵守 Direct2D 仅几何约束。
