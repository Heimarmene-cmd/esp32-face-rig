# 智能体接入

## 可运行本地命令的智能体

把命令入口和 [骨骼契约](../rig/esp32-face-v1.json) 给智能体。它可以先读取现有表情和范围，再选择动作或写出一段新的 JSON。

| 命令 | 返回或执行的操作 |
|---|---|
| `python tools/panel_face_tool.py list` | 表情、反应和力度范围 |
| `python tools/panel_face_tool.py rig` | 骨骼、控制量、数值范围和播放约定 |
| `python tools/panel_face_tool.py sample rig/curious-reaction.json --at 490` | 校验 JSON 并抽取一个归一化姿态 |
| `python tools/panel_face_tool.py react startle_recover --port COM6 --intensity 80` | 播放受惊回神 |
| `python tools/panel_face_tool.py play rig/curious-reaction.json --port COM6` | 播放 JSON 自定义关键帧 |

播放调用返回的 `queued` 表示板子已接收动作。设备从当前姿态开始播放，屏幕回传通过既有的 `@FACE2` 同步帧提供。

## 本地 MCP 客户端

安装 [MCP 依赖](../requirements-mcp.txt) 后，可以按下面的形式配置本地客户端。把 Python、脚本路径和串口替换为机器上的实际值。 [MCP 本地客户端接入说明](https://py.sdk.modelcontextprotocol.io/get-started/real-host/)

```json
{
  "mcpServers": {
    "esp32-face": {
      "command": "/absolute/path/to/python",
      "args": ["/absolute/path/to/esp32-face-rig/tools/panel_face_mcp.py", "--port", "COM6"]
    }
  }
}
```

可直接给智能体如下指令。

> 你控制 ESP32 上的面部表情。先查找已有的表情和反应，适合时直接播放。需要新动作时，读取骨骼控制量，按情境写出短关键帧，并在播放前用 sample_face_clip 校验。动作要有起势、停留和收尾。让视线、眼皮、眉毛、下颌与头部各自服务于同一个意图。
