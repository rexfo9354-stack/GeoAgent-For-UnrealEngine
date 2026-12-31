# POI标记筛选显隐 - 修改生效说明

## 根因

SET_LAYER 中文 JSON key 被 Pixel Streaming 乱码. 修复: layerList + nameHex.

## 涉及文件

- Web/pixelstreaming/yewujiemian/3/scene2.html
- Source/gameBase/UDT/Handlers/UDTSelectHandler.cpp
- Source/gameBase/UDT/UDTCommunicationSubsystem.cpp
- Source/gameBase/POIActor.cpp

## 生效步骤

1. 停止 PIE，重新编译 gameBase
2. 重启 PIE + Pixel Streaming
3. 浏览器 Ctrl+F5 -> http://127.0.0.1:5500/
4. 点击「视频」勾选/取消，场景 POI 显隐
5. Output Log 出现 SET_LAYER / Layer vis

## 协议

params.layerList = [{ nameHex, enabled }]

## Checklist

- [ ] UE rebuilt
- [ ] PIE restarted
- [ ] Ctrl+F5
- [ ] Logs OK
- [ ] Scene toggles