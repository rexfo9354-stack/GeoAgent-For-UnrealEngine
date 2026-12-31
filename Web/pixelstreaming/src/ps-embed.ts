/**
 * Pixel Streaming 嵌入引导（供大屏页面场景嵌入，如 yewujiemian/3/scene2.html）。
 * 只负责建立连接并暴露全局接口，不渲染任何控制台 UI。
 *
 * 用法（宿主页面）：
 *   <div id="ps-player"></div>
 *   <script src="ps-embed.js"></script>
 *
 * 全局接口：
 *   window.pixelStreaming        -> PixelStreaming 实例
 *   window.sendToUE(obj)         -> 发送任意 JSON/字符串到 UE
 *   window.sendAction(type,params[,sceneId]) -> 发送业务指令
 *   window.onUeEvent(fn)         -> 订阅 UE -> Web 响应
 * 连接/断开时会向 <body> 添加/移除 `ps-live` class。
 */
import {
  Config,
  Flags,
  NumericParameters,
  OptionParameters,
  TextParameters,
  PixelStreaming
} from '@epicgames-ps/lib-pixelstreamingfrontend-ue5.3';
import {
  Application,
  PixelStreamingApplicationStyle
} from '@epicgames-ps/lib-pixelstreamingfrontend-ui-ue5.3';

const defaultWsUrl = 'ws://127.0.0.1:80';
const defaultStreamerId = '';

function embedConfig(): { wsUrl: string; streamerId: string } {
  const params = new URLSearchParams(window.location.search);
  const g = (window as unknown as { PS_EMBED?: { wsUrl?: string; streamerId?: string } }).PS_EMBED;
  return {
    wsUrl: params.get('ws') || g?.wsUrl || defaultWsUrl,
    streamerId: params.get('streamer') || g?.streamerId || defaultStreamerId
  };
}

let streaming: PixelStreaming | null = null;

function setLiveClass(live: boolean) {
  document.body.classList.toggle('ps-live', live);
  const host = document.getElementById('ps-player');
  if (host) host.setAttribute('data-state', live ? 'live' : 'off');
}

const ueHandlers: Array<(evt: Record<string, unknown>) => void> = [];

function dispatchUe(raw: string) {
  try {
    const evt = JSON.parse(raw) as Record<string, unknown>;
    for (const h of ueHandlers) h(evt);
  } catch {
    const evt = { eventType: 'RAW', data: raw };
    for (const h of ueHandlers) h(evt);
  }
}

let seq = 0;
function newActionId() {
  if (typeof crypto !== 'undefined' && crypto.randomUUID) return crypto.randomUUID();
  seq += 1;
  return `act-${Date.now()}-${seq}`;
}

export function sendAction(
  actionType: string,
  params: Record<string, unknown> = {},
  sceneId = 'scene-001'
): boolean {
  return sendToUE({
    actionType,
    actionId: newActionId(),
    sceneId,
    params
  });
}

function utf8ToHex(text: string): string {
  const bytes = new TextEncoder().encode(text);
  let hex = '';
  for (let i = 0; i < bytes.length; i++) hex += bytes[i]!.toString(16).padStart(2, '0');
  return hex;
}

function utf8ToBase64(text: string): string {
  const bytes = new TextEncoder().encode(text);
  let bin = '';
  for (let i = 0; i < bytes.length; i++) bin += String.fromCharCode(bytes[i]!);
  return btoa(bin);
}

/** 与主控台 sendViewFlyTo 一致：中文 + deviceId + meshName */
export function sendViewFlyTo(
  targetId: string,
  distance?: number,
  extra?: { deviceId?: string; meshName?: string; threeMeshName?: string }
): boolean {
  const tid = String(targetId || '').trim();
  const deviceId = String(extra?.deviceId || '').trim();
  const meshName = String(extra?.meshName || extra?.threeMeshName || '').trim();
  // 嵌入页也可读 DEVICE_TREE
  let resolvedDevice = deviceId;
  let resolvedMesh = meshName;
  if (tid && (!resolvedDevice || !resolvedMesh)) {
    const root = (window as unknown as { DEVICE_TREE?: unknown[] }).DEVICE_TREE;
    const stack = Array.isArray(root) ? [...root] : [];
    while (stack.length) {
      const n = stack.pop() as {
        label?: string;
        deviceId?: string;
        threeMeshName?: string;
        children?: unknown[];
      };
      if (!n) continue;
      if (String(n.label || '').trim() === tid) {
        if (!resolvedDevice) resolvedDevice = String(n.deviceId || '').trim();
        if (!resolvedMesh) resolvedMesh = String(n.threeMeshName || '').trim();
        break;
      }
      if (Array.isArray(n.children)) stack.push(...n.children);
    }
  }
  if (!tid && !resolvedDevice && !resolvedMesh) return false;
  const params: Record<string, unknown> = {
    viewType: 'FLY_TO',
    targetId: tid,
    targetIdHex: tid ? utf8ToHex(tid) : '',
    targetIdB64: tid ? utf8ToBase64(tid) : ''
  };
  if (resolvedDevice) params.deviceId = resolvedDevice;
  if (resolvedMesh) {
    params.meshName = resolvedMesh;
    params.threeMeshName = resolvedMesh;
  }
  if (distance != null && distance > 0) params.distance = distance;
  console.log('[ps-embed FLY_TO]', params);
  return sendAction('VIEW_CONTROL', params);
}

export function sendToUE(descriptor: unknown): boolean {
  const ps = streaming;
  if (!ps) {
    console.warn('[ps-embed] 尚未连接，无法发送', descriptor);
    return false;
  }
  return ps.emitUIInteraction(descriptor as object | string);
}

export function onUeEvent(handler: (evt: Record<string, unknown>) => void) {
  ueHandlers.push(handler);
  return () => {
    const i = ueHandlers.indexOf(handler);
    if (i >= 0) ueHandlers.splice(i, 1);
  };
}

/** 清晰度：压低 MaxQP、抬高保底码率 */
function forceStreamQuality(ps: PixelStreaming) {
  ps.config.setNumericSetting(NumericParameters.MaxQP, 24);
  ps.config.setNumericSetting(NumericParameters.MinQP, 16);
  ps.config.setNumericSetting(NumericParameters.WebRTCMinBitrate, 4000);
  ps.config.setNumericSetting(NumericParameters.WebRTCMaxBitrate, 40000);
  ps.config.setNumericSetting(NumericParameters.WebRTCFPS, 30);
}

function patchSafeOptionSettings(ps: PixelStreaming) {
  const cfg = ps.config as Config & {
    setOptionSettingValue: (id: string, v: string) => void;
    getSettingOption: (id: string) => { selected: string } | undefined;
  };
  const original = cfg.setOptionSettingValue.bind(cfg);
  cfg.setOptionSettingValue = (id: string, v: string) => {
    if (v == null || v === undefined) return;
    // 同值重设会 close PC + 重订阅 → UE: wrong state: stable
    if (id === OptionParameters.StreamerId) {
      const cur = cfg.getSettingOption(OptionParameters.StreamerId)?.selected ?? '';
      if (cur === v) return;
    }
    try {
      original(id, v);
    } catch {
      /* ignore */
    }
  };
}

function forceStreamerMouseUp(streaming: PixelStreaming | null) {
  if (!streaming) return;
  const up = streaming.toStreamerHandlers.get('MouseUp');
  if (!up) return;
  up([0, 0, 0]);
  up([1, 0, 0]);
  up([2, 0, 0]);
}

let embedDragWired = false;
let embedButtonDown = false;

function wireDrag(root: HTMLElement) {
  // 只挂一次：重复 connect 会堆叠 window 监听，拖拽会越来越卡
  if (embedDragWired) return;
  embedDragWired = true;

  root.addEventListener(
    'pointerdown',
    (ev: PointerEvent) => {
      if (ev.button !== 0 && ev.button !== 2) return;
      const t = ev.target as HTMLElement | null;
      if (t?.closest?.('.scene-tag') || t?.closest?.('.dist-tag')) return;
      embedButtonDown = true;
      const video = root.querySelector('video') as HTMLVideoElement | null;
      if (video && typeof video.setPointerCapture === 'function') {
        try {
          video.setPointerCapture(ev.pointerId);
        } catch {
          /* ignore */
        }
      }
    },
    true
  );
  const release = () => {
    if (!embedButtonDown) return;
    embedButtonDown = false;
    forceStreamerMouseUp(streaming);
  };
  window.addEventListener('mouseup', release, true);
  window.addEventListener('blur', release);
  document.addEventListener('visibilitychange', () => {
    if (document.hidden) release();
  });
}

function connect() {
  const player = document.getElementById('ps-player') as HTMLElement | null;
  if (!player) return;

  const { wsUrl, streamerId } = embedConfig();

  PixelStreamingApplicationStyles.applyStyleSheet();
  player.innerHTML = '';

  const config = new Config({
    useUrlParams: false,
    initialSettings: {
      [TextParameters.SignallingServerUrl]: wsUrl,
      [OptionParameters.StreamerId]: streamerId,
      [Flags.AutoPlayVideo]: true,
      [Flags.AutoConnect]: true,
      [Flags.StartVideoMuted]: true,
      [Flags.HoveringMouseMode]: true,
      [Flags.MatchViewportResolution]: false,
      [Flags.WaitForStreamer]: true,
      [Flags.IsQualityController]: true,
      [NumericParameters.StreamerAutoJoinInterval]: 2000,
      [NumericParameters.MaxReconnectAttempts]: 10,
      [NumericParameters.MinQP]: 16,
      [NumericParameters.MaxQP]: 24,
      [NumericParameters.WebRTCFPS]: 30,
      [NumericParameters.WebRTCMinBitrate]: 4000,
      [NumericParameters.WebRTCMaxBitrate]: 40000
    }
  });

  streaming = new PixelStreaming(config);
  patchSafeOptionSettings(streaming);

  streaming.addResponseEventListener('gameBaseBusiness', (data: string) => {
    dispatchUe(data);
  });

  streaming.addEventListener('webRtcConnected', () => {
    setLiveClass(true);
  });
  streaming.addEventListener('videoEncoderAvgQP', () => setLiveClass(true));
  streaming.addEventListener('webRtcDisconnected', () => setLiveClass(false));
  streaming.addEventListener('playStreamError', () => setLiveClass(false));

  const application = new Application({
    stream: streaming,
    settingsPanelConfig: { isEnabled: false },
    statsPanelConfig: { isEnabled: false },
    fullScreenControlsConfig: { isEnabled: false },
    xrControlsConfig: { isEnabled: false },
    videoQpIndicatorConfig: { disableIndicator: true }
  });

  player.appendChild(application.rootElement);

  streaming.addEventListener('dataChannelOpen', () => {
    forceStreamQuality(streaming!);
  });

  wireDrag(player);

  window.pixelStreaming = streaming;
  window.sendToUE = sendToUE;
  window.sendAction = sendAction;
  window.sendViewFlyTo = sendViewFlyTo;
  window.onUeEvent = onUeEvent;

  setLiveClass(false);
  player.dispatchEvent(new CustomEvent('ps:ready', { detail: { streaming } }));
}

declare global {
  interface Window {
    pixelStreaming: PixelStreaming | null;
    sendToUE: (d: unknown) => void;
    sendAction: (t: string, p?: Record<string, unknown>, s?: string) => boolean;
    sendViewFlyTo: (
      targetId: string,
      distance?: number,
      extra?: { deviceId?: string; meshName?: string; threeMeshName?: string }
    ) => boolean;
    onUeEvent: (fn: (e: Record<string, unknown>) => void) => () => void;
  }
}

if (document.readyState === 'loading') {
  document.addEventListener('DOMContentLoaded', connect);
} else {
  connect();
}