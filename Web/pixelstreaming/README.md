# Pixel Streaming 业务通信（对齐 UE 编辑器菜单）

按编辑器 **像素流送** 菜单当前配置：

| 项 | 值 |
|----|----|
| 信令 | 使用远程信令服务器 / 或本机嵌入式 |
| Streamer Port | **8889**（UE ↔ 信令） |
| Viewer Port | **80**（浏览器打开播放页） |
| 编码 | **H264** |

## 正确打开方式（已绕过 404 / Public/player.html）

引擎里缺少 `Public\player.html` 时，官方 `http://127.0.0.1/` 会一直 404。  
**本工程已内置播放器**，不再依赖那份文件。

```bat
cd /d D:\UrealEngie\gameBaseFatapro\Web\pixelstreaming
start_panel.bat
```

或：

```bat
npm run build
D:\ProgramData\anaconda3\python.exe serve_dist.py
```

浏览器打开：**http://127.0.0.1:5500/**

页面默认连 **`ws://127.0.0.1:80`**（对应 UE Viewer Port=80）。

UE 侧仍需：

1. 像素流送 → Streamer **8889** / Viewer **80** / **H264**
2. **启动信令服务器**
3. **流送关卡编辑器**（或完整编辑器）

然后在网页点播放器画面开始，再用左侧按钮发 `flyTo`。

> 不要再打开旧的 `business-panel.html` 去加载 `/ps/`——那会继续 404。

## 打包 / 独立进程（非编辑器流送）

游戏进程连信令示例：

```text
-PixelStreamingURL=ws://127.0.0.1:8889 -PixelStreamingEncoderCodec=H264
```

## 蓝图挂接（业务按钮才生效）

1. `BP_GamePlayer` 父类 → `BPC_PlayerController`
2. `BP_Pawn` 父类 → `BPC_Pawn`
3. `BP_GameBase`：Default Pawn = `BP_Pawn`，Player Controller = `BP_GamePlayer`
4. 注册目标：`Register Fly Target("Building_A", Actor)` 或 Default Fly Locations / Actor Tag

## Web → UE JSON

```json
{ "cmd": "flyTo", "targetId": "Building_A" }
{ "cmd": "flyTo", "x": 1000, "y": 2000, "z": 0 }
{ "cmd": "flyToTag", "tag": "POI_Entrance" }
```

### 设备运行状态（按 POI 电力业务.设备编号）

场景里 POI 填好 **设备编号**（如 `DEV-001`），网页推送：

```json
{
  "actionType": "DEVICE_STATUS",
  "params": {
    "items": [
      { "deviceId": "DEV-001", "status": "Alarm" },
      { "deviceId": "DEV-002", "status": "正常运行", "loadPercent": 72.5 }
    ]
  }
}
```

`status` 取值（中英均可）：`Unknown/未知`、`Normal/正常运行`、`Alarm/告警`、`Fault/故障`、`Maintenance/检修`、`Offline/停运`。

旧协议：`{ "cmd": "deviceStatus", "deviceId": "DEV-001", "status": "Fault" }`

```js
pixelStreaming.emitUIInteraction({ cmd: "flyTo", targetId: "Building_A" });
```

## 架构

```
浏览器按钮
  → emitUIInteraction(JSON)
  → UPixelStreamingInput
  → ABPC_PlayerController
  → ABPC_Pawn::FlyTo*
```
