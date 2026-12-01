# ESP32 Face Rig

一套供 AI 智能体使用的 2D 面部骨骼。智能体可以选择已有表情，也可以提交 JSON 关键帧，让 ESP32 在 240 × 240 彩屏上播放。

**English** · A reusable JSON face rig for AI agents, with a working ESP32/ST7789 example. Discover the rig, play an existing reaction, or submit your own keyframes over USB. Sampling clips runs with the Python standard library.

![JSON 关键帧生成的表情](rig/curious-reaction.gif)

## 先试一个动作

在仓库目录运行以下命令。读取骨骼和采样姿态都可以离线运行。

```sh
python tools/panel_face_tool.py rig
python tools/panel_face_tool.py list
python tools/panel_face_tool.py sample rig/curious-reaction.json --at 490
```

示例里，瞳孔先转向声源，头部跟着倾斜，眉毛抬起，然后张嘴、眨眼和回神。这段动画的全部关键帧都在 [curious-reaction.json](rig/curious-reaction.json)。

## 把方法套到自己的脸上

1. **定骨骼**。头部做父节点，让眉、眼和嘴一起跟随。瞳孔和眼皮跟随眼眶，下唇跟随下颌。
2. **定控制量**。在中性姿态上定义可观察动作，比如 `look_x`、`lid_left` 和 `jaw_open`。设备把百分比转换成自己的像素、角度或变形量。
3. **定时间**。用“起势、停留、收尾”组织关键帧。AI 选动作、力度和时机，播放器负责插帧和中途接续。

例如换一张尺寸不同的脸时，按 [骨骼契约](rig/esp32-face-v1.json) 绑定 11 个控制量，就可以复用 [示例关键帧](rig/curious-reaction.json)。完整说明包括复合表情、情境变化和跨设备移植。 [构建方法](docs/animation-method.md)

## 在 ESP32 上播放

示例使用普通 ESP32 和 ST7789 240 × 240 SPI 彩屏，使用 ESP-IDF v6.1.1 构建。示例屏接 3.3V 并共地。SPI 时钟与数据接 GPIO18 和 GPIO23，复位、数据/命令、片选与背光接 GPIO17、GPIO16、GPIO14、GPIO27。屏幕地址偏移与可选摇杆、红外的引脚集中在板级配置。 [板级配置](components/board/include/board_pins.h)

```sh
idf.py set-target esp32
idf.py build
idf.py -p COM6 flash
python -m pip install -r requirements.txt
python tools/panel_face_tool.py play rig/curious-reaction.json --port COM6
```

把 `COM6` 替换成开发板的串口。运行播放命令前，退出占用该串口的监视器。固件接收整段关键帧后独立播放，新表情从当前姿态过渡。还可以通过 `set` 切到 83 种常驻表情，或用 `react` 播放 9 段情境反应。

## 给 AI 客户端使用

```sh
python -m pip install -r requirements-mcp.txt
python tools/panel_face_mcp.py --port COM6
```

在支持本地 MCP 的客户端中，把这个 Python 命令配置为 stdio 服务。AI 可调用 `get_face_rig`、`list_face_animations`、`play_face`、`sample_face_clip` 和 `play_face_clip`。 [MCP 配置与给智能体的提示](docs/ai-integration.md)

## 复现动画画面

用 GCC 或 Clang 编译同一份 C 渲染器。Python 预览需要 Pillow，编译命令中的 `gcc` 可替换成编译器路径。

```sh
python -m pip install Pillow
python components/face/tools/render_preview.py --cc gcc --clip rig/curious-reaction.json --output rig/curious-reaction.gif
```

Windows 电脑控制台使用同一个 C 渲染器的 DLL。用 MinGW 执行 `python components/face/tools/render_preview.py --cc gcc --desktop-library tools/panel_face_renderer.dll`，然后运行 `python tools/panel_control.py`。

固件的骨骼、表情和局部刷新在 [face 组件](components/face/README.md)，主程序的串口入口在 [assistant.c](main/assistant.c)。这个示例以 [MIT 许可证](LICENSE) 开源。
