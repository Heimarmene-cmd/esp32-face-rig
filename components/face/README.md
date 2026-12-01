# ESP32 屏幕表情

表情库包含 83 种可选姿态和 9 段情境反应。对话循环张合不同口型，凝视保持瞳孔方向，无语会慢慢抬眼再压低眼皮。五官沿用两像素一格的深蓝底和薄荷绿 RGB565 画法。 [表情总览](catalog.png) · [240 × 240 循环预览](preview.gif)

基础姿态在 [face_art.c](face_art.c)，循环动作的关键帧在 [face_motion.c](face_motion.c)，多段反应及其停留时间在 [face_reaction.c](face_reaction.c)。名称和中文标签分别来自 [表情清单](include/panel_face_catalog.def) 和 [反应清单](include/panel_face_reactions.def)。新增表情时把条目加在清单末尾，让已有表情在串口帧里继续使用原来的编号。

## 面部骨骼

```text
头部根节点
├── 左右眉
├── 左眼眶
│   ├── 左瞳孔
│   └── 左眼皮
├── 右眼眶
│   ├── 右瞳孔
│   └── 右眼皮
├── 上唇
└── 下颌
    └── 下唇
```

83 个表情和 9 段反应都在同一套骨骼上播放。关键帧驱动头部平移、倾斜和五官的局部动作。[骨骼求值](face_rig.c) 按父子关系计算画面。瞳孔跟随眼眶，眨眼时由眼皮遮住。张嘴时，下唇随下颌下移，嘴角仍连着上唇。[渲染器](face_renderer.c) 先在头部坐标里合成眉眼和嘴，再统一转到屏幕坐标。

摸鱼时先转动瞳孔，再带着整张脸向一侧倾斜。慢慢睡着时头部随困意低下，打哈欠时下颌张开，最后闭眼呼吸。中途选择其他表情时，头部和五官都从当前姿态及速度过渡。

固件通过 `@FACE2` 回传 39 字节的骨骼姿态。电脑控制台用同一份渲染代码合成画面，也支持旧固件回传的 `@FACE1`。表情和反应的指令可以照常使用。

自定义片段使用 [骨骼契约](../../rig/esp32-face-v1.json)。通过 `panel_face_tool.py play` 发送 JSON 后，[face_clip.c](face_clip.c) 在设备端校验并采样关键帧，动画继续由同一套骨骼绘制。可以用 [示例片段](../../rig/curious-reaction.json) 验证任意姿态的接续和在设备上播放。

## 日常表情

| 控制台 | 串口指令 | 循环动作 |
|---|---|---|
| 睡觉 | `face asleep` | 闭眼，嘴巴随呼吸缓慢张合 |
| 摸鱼 | `face slacking` | 左右偷瞄，片刻装认真，然后偷笑 |
| 发呆 | `face spacing_out` | 眼睛半睁，视线缓慢游移，偶尔眨眼 |

日常表情会持续到下一次切换。用 `face react fall_asleep` 可以先播放犯困和打哈欠，再进入睡觉。

## 人类表情的分类

目前没有公认的表情数量上限。面部动作编码系统 FACS 按可观察的肌肉动作编码。同一组动作也会随力度、左右差异和出现顺序变化。 [FACS 说明](https://www.paulekman.com/facial-action-coding-system/)

Du 等人的实验选取了 6 类基本表情和 15 类复合表情，加上中性共 22 类。后续论文补充了又怕又乐、喜悲交集两类。本项目把研究里的 17 类复合表情转成像素造型，采用项目自己的眉眼、视线和嘴形。 [原始研究](https://pmc.ncbi.nlm.nih.gov/articles/PMC3992629/) · [补充研究](https://pmc.ncbi.nlm.nih.gov/articles/PMC4734882/)

受惊研究记录了早期的快速眨眼，以及随后因人和情境而异的面部动作。本项目以约 120 毫秒的缩眼作为受惊动画的起点，随后根据所选反应切到不同的表情。 [受惊反应实验](https://pubmed.ncbi.nlm.nih.gov/4078682/) · [受惊后的面部表现](https://pmc.ncbi.nlm.nih.gov/articles/PMC6542659/)

## 情境反应

| 控制台 | 串口名称 | 动作顺序 |
|---|---|---|
| 受惊回神 | `startle_recover` | 缩眼 → 睁大眼 → 左右确认 → 松口气 → 待机 |
| 受惊警觉 | `startle_alert` | 缩眼 → 惊惧 → 扫视 → 害怕 → 专注 |
| 受惊失笑 | `startle_laugh` | 缩眼 → 吃惊 → 尴尬 → 偷笑 → 松口气 → 待机 |
| 意外惊喜 | `good_news` | 吃惊 → 惊喜 → 兴奋 → 微笑 |
| 尴尬缓和 | `awkward_recover` | 尴尬 → 窘迫 → 低头 → 微笑 → 倾听 |
| 突然明白 | `realization` | 思考 → 恍然大悟 → 惊喜 → 点头 → 专注 |
| 意外失望 | `disappointment` | 难过吃惊 → 失望 → 叹气 → 沮丧 |
| 含泪一笑 | `bittersweet` | 哭泣 → 喜悲交集 → 松口气 → 待机 |
| 慢慢睡着 | `fall_asleep` | 犯困 → 打哈欠 → 睡觉 |

例如 `face react startle_alert 80` 会以 80% 力度播放受惊警觉。力度在 0 至 100 间调整五官偏离中性姿态的幅度。反应按表中顺序播放，每个阶段有预设的停留时间，播完后维持最后的表情。

## 接入显示任务

给调用方的 ESP-IDF 组件添加 `face` 依赖，并引入 [panel_face.h](include/panel_face.h)。在同一个显示任务内，完成 `panel_display_init()` 后调用 `panel_face_open()` 清屏。用 `panel_face_set()` 或 `panel_face_set_intensity()` 更新目标表情，用 `panel_face_play_reaction()` 播放反应。周期调用 `panel_face_tick(esp_timer_get_time())` 推进动画。若屏幕临时显示了其他界面，返回表情时重新调用 `panel_face_open()`，下一次 `tick` 会重绘当前表情。

每个表情从自己的动作时间开始，切换时保留当下的姿态和运动速度。眨眼采用较快的闭合和较慢的睁开，幅度随表情平滑变化。`tick` 用单调时间计算动画，每 30 ms 至多提交一帧。驱动报错会由 `open` 或 `tick` 返回。若局部绘制途中失败，下一次 `tick` 会清屏并重绘同一套骨骼。

## 渲染验证

组件使用现有驱动的 CPU 字节序 RGB565 接口，以最多 12 个物理像素行的条带刷新。83 个姿态的桌面验证中，最大单帧局部更新为 17,376 字节，折合 10 MHz SPI 的纯数据传输约 13.9 ms。实机传输还包括窗口命令、驱动和任务调度。

在工程目录运行以下命令可用同一份 C 渲染器重新生成预览。桌面需要 Python 3、Pillow 和 GCC 或 Clang。工具会校验头部变换如何带动全脸，眼皮与下颌的独立运动，局部更新与完整重绘的像素一致性，以及反应顺序和中途切换。输出的 GIF 会从待机开始，连续播放摸鱼、发呆、入睡、受惊与对话，最后回到同一个待机画面。

```sh
python components/face/tools/render_preview.py --catalog components/face/catalog.png
```

## 参考和选择

- **DeskBuddy** 使用 240 × 240 ST7789 SPI 和 ESP32-S3，Arduino 草图依赖 Adafruit GFX、Adafruit ST7735/ST7789 和 ESP32Servo。公开仓库的根目录和说明未标明复用许可证。 [项目及构建说明](https://github.com/den4ik9591/DeskBuddy#build-it)
- **esp32-robot-face** 的 LCD 版本使用 240 × 240 ST7789、ESP32-S3、ESP-IDF v6.0.2 和自带的 RGB565 光栅器，示例以 60 MHz SPI 驱动。移植仓库根目录未标明许可证。上游 Bloub 的 MIT 条款覆盖代码，仓库明确说明仿制的角色设计不在授权范围内。 [LCD 移植](https://github.com/Sqhh99/esp32-robot-face) · [上游授权说明](https://github.com/jeremy-prt/bloub#license)
- **Otto Robot GIF Emoji** 是 MIT 授权的 240 × 240 单色资源。项目的 ESP-IDF 接入依赖 LVGL 9 或更高版本。各表情以独立的 GIF 从中性姿态起止。 [项目及依赖](https://github.com/txp666/otto-emoji-gif-component) · [MIT 许可证](https://github.com/txp666/otto-emoji-gif-component/blob/main/LICENSE)

本组件采用原创姿态和调色板，直接接入工程内的 `board`、`display` 组件和 ESP-IDF 的基础 C 库。每个姿态都能作为连续变形的目标，动画可以从任意中间姿态接续。
