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
import { installBigScreen } from './bigscreen';
import { installGisDock } from './gis-dock';

const PixelStreamingApplicationStyles = new PixelStreamingApplicationStyle();
PixelStreamingApplicationStyles.applyStyleSheet();

let streaming: PixelStreaming | null = null;
const defaultSceneId = 'scene-001';
const HUD_MAX_LINES = 40;

const logEl = document.getElementById('log') as HTMLDivElement;
let sceneHudEl: HTMLDivElement | null = null;
let sceneHudVisible = false;

function syncSceneHudToggleButton() {
  const btn = document.getElementById('btnToggleSceneHud') as HTMLButtonElement | null;
  if (!btn) {
    return;
  }
  btn.textContent = sceneHudVisible ? '收起视图' : '显示监视';
}

function setSceneHudVisible(visible: boolean) {
  sceneHudVisible = visible;
  const player = document.getElementById('player') as HTMLElement | null;
  if (player) {
    const hud = ensureSceneHud(player);
    hud.classList.toggle('is-hidden', !visible);
  }
  syncSceneHudToggleButton();
}

function ensureSceneHud(player: HTMLElement): HTMLDivElement {
  let hud = player.querySelector('#sceneHud') as HTMLDivElement | null;
  if (!hud) {
    hud = document.createElement('div');
    hud.id = 'sceneHud';
    hud.classList.add('is-hidden');
    hud.innerHTML = '<div class="hud-title">场景数据监视</div><div class="hud-body"></div>';
    player.appendChild(hud);
  }
  hud.classList.toggle('is-hidden', !sceneHudVisible);
  sceneHudEl = hud;
  return hud;
}

/** 左侧抽屉：业务 / 视图 两标签，默认收起 */
let asideWired = false;
function wireAsideConsole(): HTMLElement {
  const shell = document.getElementById('asideShell') as HTMLElement;
  const aside = document.getElementById('consoleAside') as HTMLElement;
  const toggle = document.getElementById('btnAsideToggle') as HTMLButtonElement;

  if (asideWired) {
    return shell;
  }
  asideWired = true;

  const setAsideOpen = (open: boolean) => {
    shell.classList.toggle('is-open', open);
    toggle.textContent = open ? '收起' : '控制台';
  };

  toggle.addEventListener('click', (e) => {
    e.preventDefault();
    e.stopPropagation();
    setAsideOpen(!shell.classList.contains('is-open'));
  });

  const switchTab = (tab: string) => {
    aside.querySelectorAll('.aside-tabs button').forEach((btn) => {
      btn.classList.toggle('active', (btn as HTMLElement).dataset.tab === tab);
    });
    aside.querySelectorAll('.aside-panel').forEach((panel) => {
      panel.classList.toggle('is-active', (panel as HTMLElement).dataset.panel === tab);
    });
  };

  aside.querySelectorAll('.aside-tabs button').forEach((btn) => {
    btn.addEventListener('click', (e) => {
      e.preventDefault();
      e.stopPropagation();
      const tab = (btn as HTMLElement).dataset.tab || 'biz';
      switchTab(tab);
      setAsideOpen(true);
    });
  });

  // 阻止冒泡到 PS 画面（勿用 capture）
  const stopBubble = (e: Event) => {
    e.stopPropagation();
  };
  for (const type of ['pointerdown', 'mousedown', 'mouseup', 'click', 'dblclick'] as const) {
    shell.addEventListener(type, stopBubble);
  }

  const q = <T extends HTMLElement>(id: string) => document.getElementById(id) as T;

  const bindFly = () => {
    const targetId = q<HTMLInputElement>('vcTargetId').value.trim() || '测点A';
    const distance = Number(q<HTMLInputElement>('vcDistance').value) || 1200;
    sendViewFlyTo(targetId, distance);
  };

  q<HTMLButtonElement>('btnVcTarget').addEventListener('click', bindFly);
  q<HTMLButtonElement>('btnA').addEventListener('click', () => {
    q<HTMLInputElement>('vcTargetId').value = '测点A';
    bindFly();
  });
  q<HTMLButtonElement>('btnB').addEventListener('click', () => {
    q<HTMLInputElement>('vcTargetId').value = '测点B';
    bindFly();
  });
  q<HTMLButtonElement>('btnTag').addEventListener('click', () => {
    sendAction('VIEW_CONTROL', {
      viewType: 'FLY_TO_TAG',
      tag: q<HTMLInputElement>('vcTag').value.trim() || '测点A'
    });
  });
  q<HTMLButtonElement>('btnXyz').addEventListener('click', () => {
    sendAction('VIEW_CONTROL', {
      viewType: 'FLY_TO',
      x: Number(q<HTMLInputElement>('posX').value) || 0,
      y: Number(q<HTMLInputElement>('posY').value) || 0,
      z: Number(q<HTMLInputElement>('posZ').value) || 0
    });
  });
  q<HTMLButtonElement>('btnHighlight').addEventListener('click', () => {
    sendAction('MODEL_HIGHLIGHT', {
      highlightType: q<HTMLSelectElement>('hlType').value || 'BLINK',
      shaderEffect: q<HTMLSelectElement>('hlShader').value || 'EMISSIVE',
      targetId: q<HTMLInputElement>('hlTargetId').value.trim() || '测点A',
      color: q<HTMLInputElement>('hlColor').value.trim() || '#FF0000'
    });
  });
  q<HTMLButtonElement>('btnMdExplode').addEventListener('click', () => {
    sendModelDisassemble('EXPLODE');
  });
  q<HTMLButtonElement>('btnMdAssemble').addEventListener('click', () => {
    sendModelDisassemble('ASSEMBLE');
  });
  q<HTMLButtonElement>('btnMdShortcut').addEventListener('click', () => {
    applyBusinessTargetId('Unit_01', 'MAG_UNIT');
  });
  q<HTMLButtonElement>('btnDeviceStatus').addEventListener('click', () => pushDeviceStatus());
  q<HTMLSelectElement>('deviceStatus').addEventListener('change', () => pushDeviceStatus());
  q<HTMLButtonElement>('btnBfOpenManual').addEventListener('click', () => {
    sendBuildingFloor('FOCUS');
    openBuildingFloorCard();
  });

  (window as any).__asideSwitchTab = switchTab;
  (window as any).__asideSetOpen = setAsideOpen;
  (window as any).__applyBusinessTargetId = applyBusinessTargetId;
  setAsideOpen(false);
  return shell;
}

function ensureViewDock(_player?: HTMLElement): HTMLElement {
  return wireAsideConsole();
}

let buildingFloorId = 'Object7';
let buildingFloorExpanded = false;
let buildingFloorDrawn = 0;

function sendBuildingFloor(
  floorOp: string,
  extra: Record<string, unknown> = {}
): boolean {
  return sendAction('BUILDING_FLOOR', {
    buildingId: buildingFloorId || 'Object7',
    floorOp,
    ...extra
  });
}

function openBuildingFloorCard() {
  const open = (window as Window & { openFloorToolPanel?: () => void }).openFloorToolPanel;
  if (typeof open === 'function') {
    open();
    return;
  }
  // 大屏尚未加载时：稍后再试一次
  window.setTimeout(() => {
    (window as Window & { openFloorToolPanel?: () => void }).openFloorToolPanel?.();
  }, 400);
}

function closeBuildingFloorCard() {
  (window as Window & { closeFloorToolPanel?: () => void }).closeFloorToolPanel?.();
}

function renderBuildingFloorButtons(
  floors: Array<{ index?: number; id?: string; label?: string; bound?: boolean }> | undefined,
  drawnFloor: number
) {
  const host = document.getElementById('bfFloorButtons');
  if (!host) return;
  const list =
    floors && floors.length > 0
      ? floors
      : Array.from({ length: 12 }, (_, i) => ({
          index: i + 1,
          label: `${i + 1}F`,
          bound: true
        }));
  host.innerHTML = '';
  for (const f of list) {
    const idx = Number(f.index) || 0;
    if (idx <= 0) continue;
    const btn = document.createElement('button');
    btn.type = 'button';
    btn.textContent = f.label || `${idx}F`;
    btn.dataset.floor = String(idx);
    if (idx === drawnFloor) btn.classList.add('active');
    if (f.bound === false) {
      btn.disabled = true;
      btn.title = '未绑定 Actor';
    }
    btn.addEventListener('click', (e) => {
      e.preventDefault();
      e.stopPropagation();
      sendBuildingFloor('DRAW', { floorIndex: idx });
    });
    host.appendChild(btn);
  }
}

function applyBuildingFloorsEvent(data: Record<string, unknown> | undefined) {
  if (!data) return;
  buildingFloorId = String(data.buildingId || buildingFloorId || 'Object7');
  buildingFloorExpanded = !!data.expanded;
  buildingFloorDrawn = Number(data.drawnFloor) || 0;
  const applyUi = (window as Window & {
    applyBuildingFloorsUi?: (d: Record<string, unknown>) => void;
  }).applyBuildingFloorsUi;
  if (typeof applyUi === 'function') {
    applyUi({
      ...data,
      buildingId: buildingFloorId,
      expanded: buildingFloorExpanded,
      drawnFloor: buildingFloorDrawn
    });
    return;
  }
  const floors = data.floors as
    | Array<{ index?: number; id?: string; label?: string; bound?: boolean }>
    | undefined;
  renderBuildingFloorButtons(floors, buildingFloorDrawn);
  const status = document.getElementById('bfStatus');
  if (status) {
    const warn = data.warning ? String(data.warning) : '';
    status.textContent = warn
      ? warn
      : `${buildingFloorId} · ${buildingFloorExpanded ? '已炸开' : '收拢'} · 抽出=${
          buildingFloorDrawn || '无'
        }`;
  }
  openBuildingFloorCard();
}

function wireBuildingFloorCard(_root?: HTMLElement) {
  // 楼层 UI 已迁至右侧工具栏（scene2 #ftoolFloor），由大屏脚本自行绑定
}

function printScene(kind: 'out' | 'in' | 'err' | 'info', title: string, data?: unknown) {
  const player = document.getElementById('player') as HTMLElement | null;
  if (!player) return;
  const hud = ensureSceneHud(player);
  const body = hud.querySelector('.hud-body') as HTMLDivElement;
  const t = new Date().toLocaleTimeString();
  const line = document.createElement('div');
  line.className = `hud-line hud-${kind === 'info' ? 'out' : kind}`;
  let payload = '';
  if (data !== undefined) {
    if (typeof data === 'string') {
      payload = data.length > 240 ? data.slice(0, 240) + '…' : data;
    } else {
      try {
        const s = JSON.stringify(data);
        payload = s.length > 240 ? s.slice(0, 240) + '…' : s;
      } catch {
        payload = '[unserializable]';
      }
    }
  }
  line.textContent = `[${t}] ${title}${payload ? '\n' + payload : ''}`;
  body.insertBefore(line, body.firstChild);
  while (body.childElementCount > HUD_MAX_LINES) {
    body.removeChild(body.lastChild as Node);
  }
}

const LOG_MAX_CHARS = 8000;
function log(msg: string) {
  if (!logEl) return;
  const safe = msg.length > 300 ? msg.slice(0, 300) + '…' : msg;
  const t = new Date().toLocaleTimeString();
  const next = `[${t}] ${safe}\n` + (logEl.textContent || '');
  logEl.textContent = next.length > LOG_MAX_CHARS ? next.slice(0, LOG_MAX_CHARS) : next;
}

function newActionId(): string {
  if (typeof crypto !== 'undefined' && crypto.randomUUID) {
    return crypto.randomUUID();
  }
  return `act-${Date.now()}-${Math.floor(Math.random() * 1e6)}`;
}

/** 统一下行业务指令 */
export function sendAction(
  actionType: string,
  params: Record<string, unknown> = {},
  sceneId: string = defaultSceneId
): boolean {
  return sendRaw({
    actionType,
    actionId: newActionId(),
    sceneId,
    params
  });
}

/** GIS 面板用：未连接时不弹窗，只返回 false。 */
export function sendActionQuiet(
  actionType: string,
  params: Record<string, unknown> = {},
  sceneId: string = defaultSceneId
): boolean {
  if (!streaming) return false;
  return sendRaw({
    actionType,
    actionId: newActionId(),
    sceneId,
    params
  });
}

type UeEventHandler = (evt: Record<string, unknown>) => void;
const ueEventHandlers: UeEventHandler[] = [];

export function onUeEvent(handler: UeEventHandler) {
  ueEventHandlers.push(handler);
  return () => {
    const i = ueEventHandlers.indexOf(handler);
    if (i >= 0) ueEventHandlers.splice(i, 1);
  };
}

type PoiLabelItem = {
  id: string;
  nx: number;
  ny: number;
  scale?: number;
  title?: string;
  subtitle?: string;
  showIcon?: boolean;
  showLabel?: boolean;
  color?: string;
  direction?: string;
};

function ensurePoiOverlay(player: HTMLElement): HTMLDivElement {
  let layer = player.querySelector('#poiOverlay') as HTMLDivElement | null;
  if (!layer) {
    layer = document.createElement('div');
    layer.id = 'poiOverlay';
    player.appendChild(layer);
  }
  return layer;
}

function renderPoiLabels(data: Record<string, unknown> | undefined) {
  const player = document.getElementById('player') as HTMLElement | null;
  if (!player) return;
  const layer = ensurePoiOverlay(player);
  const items = (data?.items as PoiLabelItem[] | undefined) || [];
  const video = player.querySelector('video') as HTMLVideoElement | null;
  const host = video || player;
  const rect = host.getBoundingClientRect();
  const parentRect = player.getBoundingClientRect();
  const ox = rect.left - parentRect.left;
  const oy = rect.top - parentRect.top;

  const seen = new Set<string>();
  for (const it of items) {
    if (!it?.id) continue;
    seen.add(it.id);
    const safeId = it.id.replace(/\\/g, '\\\\').replace(/"/g, '\\"');
    let el = layer.querySelector(`[data-poi-id="${safeId}"]`) as HTMLDivElement | null;
    if (!el) {
      el = document.createElement('div');
      el.dataset.poiId = it.id;
      el.innerHTML =
        '<div class="poi-panel"><div class="poi-icon"></div><div class="poi-title"></div><div class="poi-sub"></div></div>';
      layer.appendChild(el);
    }
    const dir = String(it.direction || 'vertical').toLowerCase() === 'horizontal' ? 'horizontal' : 'vertical';
    el.className = `poi-label ${dir}`;
    const scale = Math.max(0.3, Math.min(1, Number(it.scale ?? 1)));
    el.style.left = `${ox + it.nx * rect.width}px`;
    el.style.top = `${oy + it.ny * rect.height}px`;
    el.style.transform = `translate(-50%, -100%) scale(${scale})`;
    const color = it.color || '#7ec8ff';
    const icon = el.querySelector('.poi-icon') as HTMLElement;
    const title = el.querySelector('.poi-title') as HTMLElement;
    const sub = el.querySelector('.poi-sub') as HTMLElement;
    if (icon) {
      icon.style.display = it.showIcon === false ? 'none' : 'block';
      icon.style.background = `linear-gradient(180deg, ${color}, #1a7cff)`;
    }
    if (title) {
      title.style.color = color;
      title.textContent = it.showLabel === false ? '' : it.title || '';
      title.style.display = it.showLabel === false || !it.title ? 'none' : 'block';
    }
    if (sub) {
      const st = (it.subtitle || '').trim();
      sub.textContent = st;
      sub.style.display = st ? 'block' : 'none';
    }
  }
  layer.querySelectorAll('.poi-label').forEach((node) => {
    const id = (node as HTMLElement).dataset.poiId || '';
    if (!seen.has(id)) node.remove();
  });
}

function dispatchUeEvent(raw: string) {
  // 超大包直接丢弃日志路径，避免卡死（机载帧走专用 handler）
  if (raw.length > 12000) {
    try {
      const quick = JSON.parse(raw) as Record<string, unknown>;
      const etQuick = String(quick.eventType || '');
      if (etQuick === 'PATH_DRONE_FRAME' || etQuick === 'PATH_DRONE_CHUNK' ||
          etQuick === 'PLAN_VIEW_FRAME' || etQuick === 'PLAN_VIEW_CHUNK') {
        for (const h of ueEventHandlers) h(quick);
        return;
      }
    } catch {
      return;
    }
  }
  try {
    const evt = JSON.parse(raw) as Record<string, unknown>;
    const et = String(evt.eventType || '');
    // 高频机载事件：先分发给业务 handler，禁止再打 HUD / 控制台
    if (et === 'PATH_DRONE_CHUNK' || et === 'PATH_DRONE_FRAME' || et === 'PATH_DRONE_VIEW' ||
        et === 'PLAN_VIEW_CHUNK' || et === 'PLAN_VIEW_FRAME') {
      for (const h of ueEventHandlers) {
        h(evt);
      }
      return;
    }
    for (const h of ueEventHandlers) {
      h(evt);
    }
    if (et === 'POI_LABELS') {
      // 只要视频里的 UE 大标签，不画 HTML 小竖条
      const layer = document.querySelector('#poiOverlay');
      if (layer) layer.innerHTML = '';
      return;
    }
    if (et === 'BUILDING_FLOORS') {
      applyBuildingFloorsEvent(evt.data as Record<string, unknown> | undefined);
      printScene('in', 'UE ← BUILDING_FLOORS', evt.data);
      log('BUILDING_FLOORS → 楼层面板');
      return;
    }
    if (et === 'ACTION_RESULT') {
      const ok = !!evt.ok;
      const actionType = String(evt.actionType || '');
      printScene(ok ? 'in' : 'err', `UE ← ACTION_RESULT ${ok ? 'OK' : 'FAIL'} ${actionType}`, {
        actionId: evt.actionId,
        error: evt.error,
        operateType: (evt.data as Record<string, unknown> | undefined)?.operateType,
        pathCtrlRev: (evt.data as Record<string, unknown> | undefined)?.pathCtrlRev,
        affected: (evt.data as Record<string, unknown> | undefined)?.affected
      });
      log(
        `ACK ${ok ? 'OK' : 'FAIL'} ${actionType} ${evt.actionId || ''} ${
          evt.error || ''
        }`
      );
      if (!ok && actionType.toUpperCase().includes('DISASSEMBLE')) {
        const err = String(evt.error || '拆解失败');
        alert(`MODEL_DISASSEMBLE 失败：\n${err}\n\n请确认：1) 已连接并点击过画面 2) 机组 Actor 已填 EntityId=Unit_01 3) 已重新编译并 PIE`);
      }
    } else if (
      et === 'ELEMENT_CLICK' ||
      et === 'ELEMENT_DBLCLICK' ||
      et === 'SELECTION_CHANGED'
    ) {
      const data = (evt.data || {}) as Record<string, unknown>;
      const modelId = String(data.modelEntityId || '').trim();
      const elementId = String(data.elementId || data.targetId || '').trim();
      const elementType = String(data.elementType || '').trim();
      // 拆解优先用关联模型 EntityId
      applyBusinessTargetId(modelId || elementId, elementType || undefined);
      printScene('in', `UE ← ${et}`, data);
      log(`EVENT ${et} ${elementId || modelId}`);
    } else if (et) {
      printScene('in', `UE ← ${et}`);
      log(`EVENT ${et}`);
    } else {
      printScene('in', 'UE ←', raw.length > 120 ? raw.slice(0, 120) + '…' : raw);
      log('UE ← ' + (raw.length > 120 ? raw.slice(0, 120) + '…' : raw));
    }
  } catch {
    printScene('in', 'UE ←', raw.length > 120 ? raw.slice(0, 120) + '…' : raw);
    log('UE ← ' + (raw.length > 120 ? raw.slice(0, 120) + '…' : raw));
  }
}

/**
 * 官方 MatchViewport 只传 CSS 像素；Win 缩放下 DPR>1 时流分辨率偏低再被放大 → 糊。
 * 在回调里乘 devicePixelRatio（封顶 2），让 UE 按物理像素出流。
 */
const hiDpiPatchedPlayers = new WeakSet<object>();

function resolveStreamPixelSize(
  width: number,
  height: number,
  settings: ViewerSettings = loadViewerSettings()
) {
  const target = STREAM_RESOLUTIONS[settings.streamResolution];
  // 固定 4K/8K：始终请求完整分辨率，避免「选了 4K 实际只推 1080p 再放大」导致发糊
  if (target && target.width > 0 && target.height > 0) {
    return { w: target.width, h: target.height };
  }
  const dpr = Math.min(Math.max(window.devicePixelRatio || 1, 1), 2);
  return {
    w: Math.max(2, Math.round(width * dpr)),
    h: Math.max(2, Math.round(height * dpr))
  };
}

function ensureHighResStreamSettings(settings: ViewerSettings): ViewerSettings {
  const out = { ...settings };
  if (out.clarityPreset === 'uhd4k') {
    out.matchViewport = true;
    out.streamResolution = '4k';
  } else if (out.clarityPreset === 'uhd8k') {
    out.matchViewport = true;
    out.streamResolution = '8k';
  }
  return out;
}

function logActualStreamResolution() {
  const video = document.querySelector('#player video') as HTMLVideoElement | null;
  if (!video) return;
  const probe = (left = 8) => {
    if (video.videoWidth > 0) {
      const settings = loadViewerSettings();
      const target = STREAM_RESOLUTIONS[settings.streamResolution];
      const expect =
        target && target.width > 0
          ? `${target.width}×${target.height}`
          : `视口×DPR(≤2)`;
      const actual = `${video.videoWidth}×${video.videoHeight}`;
      const msg = `推流分辨率 ${actual}（期望 ${expect}）`;
      log(msg);
      printScene('info', msg);
      if (
        (settings.clarityPreset === 'uhd4k' || settings.streamResolution === '4k') &&
        video.videoWidth < 3200
      ) {
        printScene(
          'err',
          '4K 未生效：设置里开启 MatchViewport、推流分辨率选 3840×2160，点应用后重连像素流'
        );
      }
      return;
    }
    if (left > 0) window.setTimeout(() => probe(left - 1), 500);
  };
  probe();
}

function installHiDpiMatchViewport(ps: PixelStreaming) {
  const ctrl = (ps as unknown as { _webRtcController?: { videoPlayer?: {
    onMatchViewportResolutionCallback?: (w: number, h: number) => void;
    updateVideoStreamSize?: () => void;
  } } })._webRtcController;
  const videoPlayer = ctrl?.videoPlayer;
  if (!videoPlayer?.onMatchViewportResolutionCallback) {
    return;
  }
  if (hiDpiPatchedPlayers.has(videoPlayer)) {
    videoPlayer.updateVideoStreamSize?.();
    return;
  }

  const previous = videoPlayer.onMatchViewportResolutionCallback.bind(videoPlayer);
  videoPlayer.onMatchViewportResolutionCallback = (width: number, height: number) => {
    const { w, h } = resolveStreamPixelSize(width, height);
    previous(w, h);
  };
  hiDpiPatchedPlayers.add(videoPlayer);
  videoPlayer.updateVideoStreamSize?.();
}

/** 清晰度：压低 MaxQP、抬高保底码率；避免 ConstQP 导致 WAITING FOR VIDEO */
type ClarityPresetId = 'smooth' | 'standard' | 'hd' | 'ultra' | 'uhd4k' | 'uhd8k';
type StreamResolutionId = 'native' | '1080p' | '1440p' | '4k' | '8k';

interface PlanViewSettings {
  captureSize: number;
  streamFps: number;
  heightAboveBounds: number;
  boundsPadding: number;
  boundsRefreshInterval: number;
  exposureBias: number;
  enableColorLift: boolean;
}

interface ViewerSettings {
  clarityPreset: ClarityPresetId;
  streamResolution: StreamResolutionId;
  matchViewport: boolean;
  fps: number;
  panSpeed: number;
  rotateSpeed: number;
  invertPan: boolean;
  planView: PlanViewSettings;
}

const SETTINGS_STORAGE_KEY = 'ps-viewer-settings-v3';

const CLARITY_PRESETS: Record<
  ClarityPresetId,
  {
    maxQp: number;
    minQp: number;
    minBitrate: number;
    maxBitrate: number;
    label: string;
    hint?: string;
    recommendedFps?: number;
  }
> = {
  smooth: { maxQp: 32, minQp: 24, minBitrate: 2000, maxBitrate: 20000, label: '流畅' },
  standard: { maxQp: 24, minQp: 16, minBitrate: 4000, maxBitrate: 40000, label: '标准' },
  hd: { maxQp: 20, minQp: 12, minBitrate: 8000, maxBitrate: 60000, label: '高清' },
  ultra: { maxQp: 16, minQp: 10, minBitrate: 12000, maxBitrate: 80000, label: '超清' },
  uhd4k: {
    maxQp: 14,
    minQp: 8,
    minBitrate: 20000,
    maxBitrate: 120000,
    label: '4K',
    recommendedFps: 30,
    hint: '建议开启 MatchViewport，帧率 24–30，千兆内网'
  },
  uhd8k: {
    maxQp: 12,
    minQp: 6,
    minBitrate: 50000,
    maxBitrate: 200000,
    label: '8K',
    recommendedFps: 24,
    hint: '需高性能 GPU + 万兆/专线；建议分辨率选 8K 且帧率 ≤24'
  }
};

const STREAM_RESOLUTIONS: Record<
  StreamResolutionId,
  { label: string; width: number; height: number } | null
> = {
  native: { label: '跟随浏览器视口', width: 0, height: 0 },
  '1080p': { label: '1920 × 1080', width: 1920, height: 1080 },
  '1440p': { label: '2560 × 1440', width: 2560, height: 1440 },
  '4k': { label: '3840 × 2160 (4K)', width: 3840, height: 2160 },
  '8k': { label: '7680 × 4320 (8K)', width: 7680, height: 4320 }
};

const DEFAULT_PLAN_VIEW_SETTINGS: PlanViewSettings = {
  captureSize: 384,
  streamFps: 1.5,
  heightAboveBounds: 5000,
  boundsPadding: 1.12,
  boundsRefreshInterval: 2,
  exposureBias: 1.25,
  enableColorLift: true
};

const DEFAULT_VIEWER_SETTINGS: ViewerSettings = {
  clarityPreset: 'standard',
  streamResolution: 'native',
  matchViewport: false,
  fps: 30,
  // 滑动条中间：pan 0~1.5 → 0.75（相对上一版 1.5 再降 50%）；rotate 0~1 → 0.5
  panSpeed: 0.75,
  rotateSpeed: 0.5,
  invertPan: false,
  planView: { ...DEFAULT_PLAN_VIEW_SETTINGS }
};

function normalizePlanViewSettings(raw?: Partial<PlanViewSettings>): PlanViewSettings {
  const d = DEFAULT_PLAN_VIEW_SETTINGS;
  return {
    captureSize: [320, 384, 480].includes(Number(raw?.captureSize))
      ? Number(raw?.captureSize)
      : d.captureSize,
    streamFps: Number(raw?.streamFps) || d.streamFps,
    heightAboveBounds: Number(raw?.heightAboveBounds) || d.heightAboveBounds,
    boundsPadding: Number(raw?.boundsPadding) || d.boundsPadding,
    boundsRefreshInterval: Number(raw?.boundsRefreshInterval) || d.boundsRefreshInterval,
    exposureBias: Number.isFinite(Number(raw?.exposureBias)) ? Number(raw?.exposureBias) : d.exposureBias,
    enableColorLift: raw?.enableColorLift !== false
  };
}

function loadViewerSettings(): ViewerSettings {
  try {
    const raw = localStorage.getItem(SETTINGS_STORAGE_KEY);
    if (!raw) return { ...DEFAULT_VIEWER_SETTINGS };
    const parsed = JSON.parse(raw) as Partial<ViewerSettings>;
    return {
      clarityPreset: CLARITY_PRESETS[parsed.clarityPreset as ClarityPresetId]
        ? (parsed.clarityPreset as ClarityPresetId)
        : DEFAULT_VIEWER_SETTINGS.clarityPreset,
      streamResolution: STREAM_RESOLUTIONS[parsed.streamResolution as StreamResolutionId]
        ? (parsed.streamResolution as StreamResolutionId)
        : DEFAULT_VIEWER_SETTINGS.streamResolution,
      matchViewport: !!parsed.matchViewport,
      fps: Number(parsed.fps) || DEFAULT_VIEWER_SETTINGS.fps,
      panSpeed: Number.isFinite(Number(parsed.panSpeed))
        ? Math.min(1.5, Math.max(0, Number(parsed.panSpeed)))
        : DEFAULT_VIEWER_SETTINGS.panSpeed,
      rotateSpeed: Number.isFinite(Number(parsed.rotateSpeed))
        ? Math.min(1, Math.max(0, Number(parsed.rotateSpeed)))
        : DEFAULT_VIEWER_SETTINGS.rotateSpeed,
      invertPan: !!parsed.invertPan,
      planView: normalizePlanViewSettings(parsed.planView)
    };
  } catch {
    return { ...DEFAULT_VIEWER_SETTINGS };
  }
}

function saveViewerSettings(settings: ViewerSettings) {
  localStorage.setItem(SETTINGS_STORAGE_KEY, JSON.stringify(settings));
}

function applyStreamQuality(ps: PixelStreaming, settings: ViewerSettings = loadViewerSettings()) {
  const preset = CLARITY_PRESETS[settings.clarityPreset] ?? CLARITY_PRESETS.standard;
  // NumericParameters 里码率单位是 kbps；库会再 *1000 发给 UE
  ps.config.setNumericSetting(NumericParameters.MaxQP, preset.maxQp);
  ps.config.setNumericSetting(NumericParameters.MinQP, preset.minQp);
  ps.config.setNumericSetting(NumericParameters.WebRTCMinBitrate, preset.minBitrate);
  ps.config.setNumericSetting(NumericParameters.WebRTCMaxBitrate, preset.maxBitrate);
  ps.config.setNumericSetting(NumericParameters.WebRTCFPS, settings.fps);
  log(
    `编码器：${preset.label} MaxQP=${preset.maxQp} MinBitrate=${preset.minBitrate / 1000}Mbps FPS=${settings.fps}`
  );
}

function applyOrbitSettings(settings: ViewerSettings = loadViewerSettings(), actionId: string = newActionId()) {
  return sendRaw({
    actionType: 'VIEW_CONTROL',
    actionId,
    sceneId: defaultSceneId,
    params: {
      viewType: 'ORBIT_SETTINGS',
      panSpeed: settings.panSpeed,
      rotateSpeed: settings.rotateSpeed,
      invertLeftMousePan: settings.invertPan
    }
  })
    ? actionId
    : null;
}

function applyPlanViewSettings(
  plan: PlanViewSettings = loadViewerSettings().planView,
  actionId: string = newActionId()
) {
  return sendRaw({
    actionType: 'PLAN_CAPTURE',
    actionId,
    sceneId: defaultSceneId,
    params: {
      operateType: 'CONFIG',
      captureSize: plan.captureSize,
      streamFps: plan.streamFps,
      heightAboveBounds: plan.heightAboveBounds,
      boundsPadding: plan.boundsPadding,
      boundsRefreshInterval: plan.boundsRefreshInterval,
      exposureBias: plan.exposureBias,
      enableColorLift: plan.enableColorLift
    }
  })
    ? actionId
    : null;
}

let pendingSettingsActionId: string | null = null;
let pendingPlanSettingsActionId: string | null = null;
let pendingSettingsTimeout = 0;

function setSettingsApplyStatus(kind: 'ok' | 'err' | 'pending' | 'info' | 'idle', text: string) {
  const statusEl = document.getElementById('settingsApplyStatus');
  if (!statusEl) return;
  statusEl.className = `set-apply-status${kind === 'idle' ? '' : ` is-${kind}`}`;
  statusEl.textContent = text;
}

function flashSettingsToast(text: string) {
  const w = window as Window & { showToast?: (msg: string) => void };
  if (typeof w.showToast === 'function') {
    w.showToast(text);
    return;
  }
  printScene('info', text);
}

function finishSettingsApply(
  kind: 'ok' | 'err' | 'info',
  statusText: string,
  toastText?: string
) {
  if (pendingSettingsTimeout) {
    window.clearTimeout(pendingSettingsTimeout);
    pendingSettingsTimeout = 0;
  }
  pendingSettingsActionId = null;
  pendingPlanSettingsActionId = null;
  setSettingsApplyStatus(kind, statusText);
  if (toastText) flashSettingsToast(toastText);

  const btn = document.getElementById('btnApplySettings') as HTMLButtonElement | null;
  if (!btn) return;
  const prev = btn.dataset.defaultLabel || btn.textContent || '应用设置';
  btn.dataset.defaultLabel = prev;
  if (kind === 'ok') {
    btn.textContent = '已应用 ✓';
    window.setTimeout(() => {
      btn.textContent = prev;
    }, 1600);
  }
}

onUeEvent((evt) => {
  if (String(evt.eventType || '') !== 'ACTION_RESULT') return;
  const actionId = String(evt.actionId || '');
  const actionType = String(evt.actionType || '').toUpperCase();

  if (actionType === 'PLAN_CAPTURE' && actionId && actionId === pendingPlanSettingsActionId) {
    const data = (evt.data as Record<string, unknown> | undefined) || {};
    const ok = evt.ok !== false;
    pendingPlanSettingsActionId = null;
    if (ok) {
      const fps = Number(data.streamFps);
      const size = Number(data.captureWidth);
      setSettingsApplyStatus(
        'ok',
        `俯视推流已更新 · ${Number.isFinite(size) ? size : '-'}px @ ${
          Number.isFinite(fps) ? fps.toFixed(1) : '-'
        }fps`,
        '俯视参数已应用'
      );
    } else {
      setSettingsApplyStatus(
        'err',
        `俯视参数失败：${String(evt.error || 'PlanViewCaptureService missing')}`,
        '俯视参数应用失败'
      );
    }
    return;
  }

  if (!actionId || actionId !== pendingSettingsActionId) return;
  if (actionType !== 'VIEW_CONTROL') return;

  const data = (evt.data as Record<string, unknown> | undefined) || {};
  const ok = evt.ok !== false;
  if (ok) {
    const pan = Number(data.panSpeed);
    const rot = Number(data.rotateSpeed);
    const invert = !!data.invertLeftMousePan;
    finishSettingsApply(
      'ok',
      `应用成功 · 平移 ${Number.isFinite(pan) ? pan.toFixed(1) : '-'} · 旋转 ${
        Number.isFinite(rot) ? rot.toFixed(2) : '-'
      }${invert ? ' · 已反转平移' : ''}`,
      '设置已应用'
    );
    return;
  }
  finishSettingsApply(
    'err',
    `轨道参数失败：${String(evt.error || 'Orbit pawn missing（请 PIE 运行）')}`,
    '轨道参数应用失败'
  );
});

function syncViewerSettingsToForm(settings: ViewerSettings = loadViewerSettings()) {
  document.querySelectorAll<HTMLButtonElement>('#settingsClarityPresets [data-clarity]').forEach((btn) => {
    btn.classList.toggle('is-on', btn.dataset.clarity === settings.clarityPreset);
  });
  const fpsEl = document.getElementById('settingsFps') as HTMLSelectElement | null;
  if (fpsEl) fpsEl.value = String(settings.fps);
  const mvEl = document.getElementById('settingsMatchViewport') as HTMLInputElement | null;
  if (mvEl) mvEl.checked = settings.matchViewport;
  const resEl = document.getElementById('settingsStreamResolution') as HTMLSelectElement | null;
  if (resEl) resEl.value = settings.streamResolution;
  const clarityHint = document.getElementById('settingsClarityHint');
  const preset = CLARITY_PRESETS[settings.clarityPreset];
  if (clarityHint) {
    clarityHint.textContent =
      preset?.hint ||
      '数值越低越清晰，码率越高细节越好；4K/8K 需开启 MatchViewport 并选择对应分辨率。';
  }
  const asideMv = document.getElementById('matchViewport') as HTMLInputElement | null;
  if (asideMv) asideMv.checked = settings.matchViewport;
  const panEl = document.getElementById('settingsPanSpeed') as HTMLInputElement | null;
  if (panEl) panEl.value = String(settings.panSpeed);
  const panVal = document.getElementById('settingsPanSpeedVal');
  if (panVal) panVal.textContent = settings.panSpeed.toFixed(2);
  const rotEl = document.getElementById('settingsRotateSpeed') as HTMLInputElement | null;
  if (rotEl) rotEl.value = String(settings.rotateSpeed);
  const rotVal = document.getElementById('settingsRotateSpeedVal');
  if (rotVal) rotVal.textContent = settings.rotateSpeed.toFixed(2);
  const invEl = document.getElementById('settingsInvertPan') as HTMLInputElement | null;
  if (invEl) invEl.checked = settings.invertPan;

  const pv = settings.planView;
  const capEl = document.getElementById('settingsPlanCaptureSize') as HTMLSelectElement | null;
  if (capEl) capEl.value = String(pv.captureSize);
  const fpsPlan = document.getElementById('settingsPlanFps') as HTMLInputElement | null;
  if (fpsPlan) fpsPlan.value = String(pv.streamFps);
  const fpsPlanVal = document.getElementById('settingsPlanFpsVal');
  if (fpsPlanVal) fpsPlanVal.textContent = pv.streamFps.toFixed(1);
  const hEl = document.getElementById('settingsPlanHeight') as HTMLInputElement | null;
  if (hEl) hEl.value = String(pv.heightAboveBounds);
  const hVal = document.getElementById('settingsPlanHeightVal');
  if (hVal) hVal.textContent = String(Math.round(pv.heightAboveBounds));
  const padEl = document.getElementById('settingsPlanPadding') as HTMLInputElement | null;
  if (padEl) padEl.value = String(pv.boundsPadding);
  const padVal = document.getElementById('settingsPlanPaddingVal');
  if (padVal) padVal.textContent = pv.boundsPadding.toFixed(2);
  const expEl = document.getElementById('settingsPlanExposure') as HTMLInputElement | null;
  if (expEl) expEl.value = String(pv.exposureBias);
  const expVal = document.getElementById('settingsPlanExposureVal');
  if (expVal) expVal.textContent = pv.exposureBias.toFixed(1);
  const liftEl = document.getElementById('settingsPlanColorLift') as HTMLInputElement | null;
  if (liftEl) liftEl.checked = pv.enableColorLift;
}

function readViewerSettingsFromForm(): ViewerSettings {
  const activePreset =
    document.querySelector<HTMLButtonElement>('#settingsClarityPresets [data-clarity].is-on')?.dataset
      .clarity ?? 'standard';
  const clarityPreset = CLARITY_PRESETS[activePreset as ClarityPresetId]
    ? (activePreset as ClarityPresetId)
    : 'standard';
  const fps = Number((document.getElementById('settingsFps') as HTMLSelectElement | null)?.value) || 30;
  const matchViewport =
    (document.getElementById('settingsMatchViewport') as HTMLInputElement | null)?.checked === true;
  const streamResolutionRaw =
    (document.getElementById('settingsStreamResolution') as HTMLSelectElement | null)?.value ||
    'native';
  const streamResolution = STREAM_RESOLUTIONS[streamResolutionRaw as StreamResolutionId]
    ? (streamResolutionRaw as StreamResolutionId)
    : 'native';
  const panRaw = Number((document.getElementById('settingsPanSpeed') as HTMLInputElement | null)?.value);
  const panSpeed = Number.isFinite(panRaw)
    ? Math.min(1.5, Math.max(0, panRaw))
    : DEFAULT_VIEWER_SETTINGS.panSpeed;
  const rotRaw = Number((document.getElementById('settingsRotateSpeed') as HTMLInputElement | null)?.value);
  const rotateSpeed = Number.isFinite(rotRaw)
    ? Math.min(1, Math.max(0, rotRaw))
    : DEFAULT_VIEWER_SETTINGS.rotateSpeed;
  const invertPan =
    (document.getElementById('settingsInvertPan') as HTMLInputElement | null)?.checked === true;
  const planView = normalizePlanViewSettings({
    captureSize: Number((document.getElementById('settingsPlanCaptureSize') as HTMLSelectElement | null)?.value),
    streamFps: Number((document.getElementById('settingsPlanFps') as HTMLInputElement | null)?.value),
    heightAboveBounds: Number((document.getElementById('settingsPlanHeight') as HTMLInputElement | null)?.value),
    boundsPadding: Number((document.getElementById('settingsPlanPadding') as HTMLInputElement | null)?.value),
    boundsRefreshInterval: DEFAULT_PLAN_VIEW_SETTINGS.boundsRefreshInterval,
    exposureBias: Number((document.getElementById('settingsPlanExposure') as HTMLInputElement | null)?.value),
    enableColorLift:
      (document.getElementById('settingsPlanColorLift') as HTMLInputElement | null)?.checked !== false
  });
  return { clarityPreset, streamResolution, matchViewport, fps, panSpeed, rotateSpeed, invertPan, planView };
}

function applyViewerSettingsFromModal() {
  const prev = loadViewerSettings();
  let next = ensureHighResStreamSettings(readViewerSettingsFromForm());
  const preset = CLARITY_PRESETS[next.clarityPreset] ?? CLARITY_PRESETS.standard;
  if (preset.recommendedFps && next.fps > preset.recommendedFps) {
    next.fps = preset.recommendedFps;
    const fpsEl = document.getElementById('settingsFps') as HTMLSelectElement | null;
    if (fpsEl) fpsEl.value = String(next.fps);
  }
  saveViewerSettings(next);
  syncViewerSettingsToForm(next);

  let streamApplied = false;
  if (streaming) {
    applyStreamQuality(streaming, next);
    streamApplied = true;
  }

  const asideMv = document.getElementById('matchViewport') as HTMLInputElement | null;
  if (asideMv) asideMv.checked = next.matchViewport;

  const matchViewportChanged = prev.matchViewport !== next.matchViewport;
  const streamResChanged = prev.streamResolution !== next.streamResolution;
  const clarityChanged = prev.clarityPreset !== next.clarityPreset;
  const streamHint = streamApplied
    ? `画质 ${preset.label} / ${next.fps}fps 已下发`
    : '画质未下发（请先连接像素流）';
  const reconnectHint =
    matchViewportChanged || streamResChanged || clarityChanged
      ? next.matchViewport
        ? `；分辨率 ${STREAM_RESOLUTIONS[next.streamResolution]?.label || next.streamResolution} — 请点「重连」`
        : '；MatchViewport 已关闭，请重连'
      : '';

  setSettingsApplyStatus('pending', `${streamHint}${reconnectHint} · 正在同步轨道与俯视参数…`);

  const actionId = newActionId();
  const planActionId = newActionId();
  pendingSettingsActionId = actionId;
  pendingPlanSettingsActionId = planActionId;
  if (pendingSettingsTimeout) window.clearTimeout(pendingSettingsTimeout);
  pendingSettingsTimeout = window.setTimeout(() => {
    if (pendingSettingsActionId !== actionId && pendingPlanSettingsActionId !== planActionId) return;
    if (streamApplied) {
      finishSettingsApply(
        'info',
        `${streamHint}${reconnectHint}；参数已发送，UE 未回执（请确认 PIE 已运行）`,
        '画质已应用，等待 UE 确认'
      );
    } else {
      finishSettingsApply(
        'err',
        '应用失败：请先连接像素流并 PIE 运行',
        '请先连接像素流'
      );
    }
  }, 3500);

  const orbitSent = applyOrbitSettings(next, actionId);
  const planSent = applyPlanViewSettings(next.planView, planActionId);
  if (!orbitSent && !planSent) {
    if (streamApplied) {
      finishSettingsApply(
        'info',
        `${streamHint}${reconnectHint}；轨道参数未发送（DataChannel 未就绪）`,
        '画质已应用'
      );
    } else {
      finishSettingsApply('err', '应用失败：请先连接像素流', '请先连接像素流');
    }
  }
}

function openSettingsModal() {
  const modal = document.getElementById('settingsModal');
  if (!modal) {
    console.warn('[settings] missing #settingsModal — 请刷新页面或重新 npm run build');
    printScene('err', '设置面板未加载，请 Ctrl+F5 强刷页面');
    return;
  }
  if (modal.parentElement !== document.body) {
    document.body.appendChild(modal);
  }
  closeWeatherModal();
  closeDroneModal({ quiet: true });
  closeRobotModal({ quiet: true });
  closeWalkModal({ quiet: true });
  syncViewerSettingsToForm();
  setSettingsApplyStatus('idle', '');
  modal.classList.add('is-open');
}

function closeSettingsModal() {
  document.getElementById('settingsModal')?.classList.remove('is-open');
}

function wireSettingsModal() {
  syncViewerSettingsToForm();
  document.getElementById('btnSettingsClose')?.addEventListener('click', closeSettingsModal);
  document.getElementById('btnApplySettings')?.addEventListener('click', applyViewerSettingsFromModal);

  document.querySelectorAll<HTMLButtonElement>('#settingsClarityPresets [data-clarity]').forEach((btn) => {
    btn.addEventListener('click', () => {
      document.querySelectorAll<HTMLButtonElement>('#settingsClarityPresets [data-clarity]').forEach((b) => {
        b.classList.toggle('is-on', b === btn);
      });
      const id = btn.dataset.clarity as ClarityPresetId;
      const hint = document.getElementById('settingsClarityHint');
      const preset = CLARITY_PRESETS[id];
      if (hint && preset) {
        hint.textContent =
          preset.hint ||
          '数值越低越清晰，码率越高细节越好；4K/8K 需开启 MatchViewport 并选择对应分辨率。';
      }
      if (id === 'uhd4k') {
        const mv = document.getElementById('settingsMatchViewport') as HTMLInputElement | null;
        const res = document.getElementById('settingsStreamResolution') as HTMLSelectElement | null;
        if (mv) mv.checked = true;
        if (res) res.value = '4k';
      } else if (id === 'uhd8k') {
        const mv = document.getElementById('settingsMatchViewport') as HTMLInputElement | null;
        const res = document.getElementById('settingsStreamResolution') as HTMLSelectElement | null;
        if (mv) mv.checked = true;
        if (res) res.value = '8k';
      }
    });
  });

  const bindSlider = (id: string, valId: string, digits: number) => {
    const input = document.getElementById(id) as HTMLInputElement | null;
    const val = document.getElementById(valId);
    if (!input || !val) return;
    const sync = () => {
      val.textContent = Number(input.value).toFixed(digits);
    };
    input.addEventListener('input', sync);
    sync();
  };
  bindSlider('settingsPanSpeed', 'settingsPanSpeedVal', 2);
  bindSlider('settingsRotateSpeed', 'settingsRotateSpeedVal', 2);
  bindSlider('settingsPlanFps', 'settingsPlanFpsVal', 1);
  bindSlider('settingsPlanHeight', 'settingsPlanHeightVal', 0);
  bindSlider('settingsPlanPadding', 'settingsPlanPaddingVal', 2);
  bindSlider('settingsPlanExposure', 'settingsPlanExposureVal', 1);
}

wireSettingsModal();

/** 大屏 topbar 设置按钮（scene2 合并后由事件委托触发，不依赖 inline onclick） */
document.addEventListener(
  'click',
  (ev) => {
    const target = ev.target as HTMLElement | null;
    const btn = (target?.closest?.('#btnOpenSettings')
      || target?.closest?.('.icon-btn[title="设置"]')) as HTMLElement | null;
    if (!btn) return;
    ev.preventDefault();
    ev.stopPropagation();
    openSettingsModal();
  },
  true
);

// 点击遮罩关闭
document.getElementById('settingsModal')?.addEventListener('click', (ev) => {
  if (ev.target === ev.currentTarget) closeSettingsModal();
});

function wireVideoWaitDiagnostics(ps: PixelStreaming) {
  let gotVideo = false;
  const t0 = Date.now();
  ps.addEventListener('videoInitialized', () => {
    gotVideo = true;
    log('视频首帧已到 (videoInitialized)');
    printScene('info', '视频已就绪');
    window.setTimeout(() => logActualStreamResolution(), 1500);
  });
  ps.addEventListener('playStream', () => log('playStream'));
  ps.addEventListener('playStreamRejected', (e: any) => {
    log('playStreamRejected: ' + (e?.data?.reason || e));
    printScene('err', '浏览器拒绝自动播放 — 请点击画面中央');
  });
  window.setTimeout(() => {
    if (gotVideo) return;
    printScene(
      'err',
      `仍 WAITING FOR VIDEO（${Math.round((Date.now() - t0) / 1000)}s）。常见：①未 PIE ②编码器过重已改软配置请重启编辑器 ③点一下画面触发播放`
    );
    try {
      ps.play?.();
    } catch {
      /* ignore */
    }
  }, 8000);
}

/**
 * 官方 SettingOption.selected 在 value===undefined 时会 e.split 崩溃
 *（常见于 PreferredCodec 统计尚未就绪，或 StreamerId 自动选中为空）。
 *
 * 更关键：StreamerId 每次 set（即便值相同）都会 close PeerConnection + 重新 subscribe，
 * 与在途 answer 打架 → UE 报 Failed to set remote answer sdp: Called in wrong state: stable。
 */
function patchSafeOptionSettings(ps: PixelStreaming) {
  const cfg = ps.config as Config & {
    setOptionSettingValue: (id: string, value: string) => void;
    getSettingOption: (id: string) => { selected: string } | undefined;
  };
  const original = cfg.setOptionSettingValue.bind(cfg);
  cfg.setOptionSettingValue = (id: string, value: string) => {
    if (value == null || value === undefined) {
      return;
    }
    if (id === OptionParameters.StreamerId) {
      const cur = cfg.getSettingOption(OptionParameters.StreamerId)?.selected ?? '';
      if (cur === value) {
        return;
      }
    }
    try {
      original(id, value);
    } catch (err) {
      console.warn('[PS] setOptionSettingValue ignored', id, value, err);
    }
  };
}

function disconnectStreaming() {
  if (!streaming) return;
  try {
    streaming.disconnect?.();
  } catch {
    /* ignore */
  }
  streaming = null;
  window.pixelStreaming = undefined;
}

function connect() {
  const wsUrl = (document.getElementById('wsUrl') as HTMLInputElement).value.trim();
  // 留空 = 信令列表里自动选第一个（编辑器一般为 Editor）
  // 切勿写死已掉线的名字，否则会一直 WAITING FOR xxx TO BECOME AVAILABLE
  const streamerIdInput =
    (document.getElementById('streamerId') as HTMLInputElement | null)?.value.trim() || '';
  const streamerId = streamerIdInput;
  // 默认关闭：MatchViewport 会 Resize 整个编辑器窗口，高度被压矮且无法最大化
  const savedSettings = loadViewerSettings();
  const matchViewport = savedSettings.matchViewport;
  const clarityPreset = CLARITY_PRESETS[savedSettings.clarityPreset] ?? CLARITY_PRESETS.standard;
  const asideMvOnConnect = document.getElementById('matchViewport') as HTMLInputElement | null;
  if (asideMvOnConnect) asideMvOnConnect.checked = matchViewport;
  const player = document.getElementById('player') as HTMLElement;
  disconnectStreaming();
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
      [Flags.MatchViewportResolution]: matchViewport,
      [Flags.WaitForStreamer]: true,
      [Flags.IsQualityController]: true,
      [NumericParameters.StreamerAutoJoinInterval]: 1500,
      [NumericParameters.MaxReconnectAttempts]: 120,
      [NumericParameters.MinQP]: clarityPreset.minQp,
      [NumericParameters.MaxQP]: clarityPreset.maxQp,
      [NumericParameters.WebRTCFPS]: savedSettings.fps,
      [NumericParameters.WebRTCMinBitrate]: clarityPreset.minBitrate,
      [NumericParameters.WebRTCMaxBitrate]: clarityPreset.maxBitrate
    }
  });

  streaming = new PixelStreaming(config);
  patchSafeOptionSettings(streaming);
  wireVideoWaitDiagnostics(streaming);

  streaming.addResponseEventListener('gameBaseBusiness', (data: string) => {
    dispatchUeEvent(data);
  });

  streaming.addEventListener('webRtcConnected', () => {
    log('WebRTC 已连接');
    printScene('info', 'WebRTC 已连接');
    if (matchViewport) {
      installHiDpiMatchViewport(streaming!);
    }
  });
  streaming.addEventListener('webRtcDisconnected', () => {
    log('WebRTC 断开');
    printScene('err', 'WebRTC 断开 — 若出现 WAITING FOR EDITOR：请在 UE 停 PIE → 再开 Pixel Streaming → 再 PIE → 网页点重连');
    const layer = document.querySelector('#poiOverlay');
    if (layer) layer.innerHTML = '';
  });
  streaming.addEventListener('dataChannelOpen', () => {
    log('DataChannel 已打开，可以发送业务指令');
    printScene('info', 'DataChannel 已打开，可点左侧测试按钮');
    if (matchViewport) {
      installHiDpiMatchViewport(streaming!);
    }
    applyStreamQuality(streaming!);
    applyOrbitSettings();
    sendAction('POI_OVERLAY', { enabled: false });
    const layer = document.querySelector('#poiOverlay');
    if (layer) layer.innerHTML = '';
    // 大屏标记筛选：DataChannel 就绪后再拉 UE 业务类别
    document.dispatchEvent(new CustomEvent('ps:datachannel'));
    const pullCats = () => {
      const w = window as Window & { requestMarkerCategories?: () => boolean };
      w.requestMarkerCategories?.();
    };
    setTimeout(pullCats, 300);
    setTimeout(pullCats, 1500);
  });

  let emptyStreamerStreak = 0;
  streaming.addEventListener('streamerListMessage', (e: any) => {
    const list = e?.data?.messageStreamerList;
    const ids: string[] = list?.ids ?? list?.streamers ?? [];
    const autoId = e?.data?.autoSelectedStreamerId;
    log(
      'Streamer 列表: ' +
        (ids.length ? JSON.stringify(ids) : '(空)') +
        (autoId ? ' → 自动选中 ' + autoId : '')
    );

    if (ids.length > 0 && streaming) {
      emptyStreamerStreak = 0;
      const input = document.getElementById('streamerId') as HTMLInputElement | null;
      const preferred = (input?.value || streamerId || '').trim();
      const current =
        streaming.config.getSettingOption(OptionParameters.StreamerId)?.selected?.trim() || '';
      // 库已自动选中则只同步输入框；切勿重复 set（会拆掉正在协商的 PC）
      const pick =
        autoId ||
        (preferred && ids.includes(preferred) ? preferred : '') ||
        (current && ids.includes(current) ? current : '') ||
        ids[0];
      if (input && pick) input.value = pick;
      if (pick && pick !== current) {
        try {
          streaming.config.setOptionSettingValue(OptionParameters.StreamerId, pick);
          log(`已选用 StreamerId=${pick}`);
          printScene('info', `已选用 Streamer：${pick}`);
        } catch (err) {
          console.warn('[PS] set StreamerId failed', err);
        }
      }
      return;
    }

    emptyStreamerStreak += 1;
    if (emptyStreamerStreak === 1 || emptyStreamerStreak % 5 === 0) {
      printScene(
        'err',
        'WAITING：信令 streamerList 为空（UE 未挂上 8889）。处理：①停 PIE ②编辑器开「像素流送」③再 PIE ④网页点「连接/重连」'
      );
    }
  });
  streaming.addEventListener('streamRejected', () => log('流被拒绝'));
  streaming.addEventListener('playStreamError', (e: any) => log('播放错误: ' + (e?.data || '')));

  // 关闭默认 StatsPanel：长时间 getStats + DOM 更新会拖慢主线程，拖拽时最明显
  const application = new Application({
    stream: streaming,
    onColorModeChanged: (isLightMode) =>
      PixelStreamingApplicationStyles.setColorMode(isLightMode),
    statsPanelConfig: { isEnabled: false },
    settingsPanelConfig: { isEnabled: false }
  });

  player.appendChild(application.rootElement);
  if (matchViewport) {
    installHiDpiMatchViewport(streaming);
  }
  ensureSceneHud(player);
  ensureViewDock();
  syncSceneHudToggleButton();
  printScene(
    'info',
    matchViewport
      ? '等待连接… MatchViewport 已开（编辑器可能缩放）'
      : '等待连接… 请先 PIE + 像素流送；StreamerId 可留空自动选'
  );
  window.pixelStreaming = streaming;
  window.sendAction = sendAction;
  window.onUeEvent = onUeEvent;
  window.sendToUE = sendRaw;
  window.sendViewFlyTo = sendViewFlyTo;
  wirePlayerInput(player);
  log(
    'Connecting → ' +
      wsUrl +
      ' streamer=' +
      (streamerId || '(auto)') +
      (matchViewport ? ' (MatchViewport=ON)' : ' (MatchViewport=OFF)')
  );
}

function forceStreamerMouseUp() {
  if (!streaming) return;
  const up = streaming.toStreamerHandlers.get('MouseUp');
  if (!up) return;
  // button: 0=LMB, 1=MMB, 2=RMB — 坐标用 0 即可，UE 只关心按键抬起
  up([0, 0, 0]);
  up([1, 0, 0]);
  up([2, 0, 0]);
}

/** 避免「连接/重连」反复挂接 window/#player 监听导致拖拽越来越卡 */
let playerInputWired = false;
let anyButtonDownOnPlayer = false;
let lastFlyCmdAt = 0;

function onPlayerDblClick(ev: MouseEvent) {
  if (ev.button !== 0) return;
  // 阻止 PS 再发 MouseDouble，避免与 UE 双击计时叠成「第三次才飞」
  ev.preventDefault();
  ev.stopPropagation();
  ev.stopImmediatePropagation();
  anyButtonDownOnPlayer = false;
  forceStreamerMouseUp();
  const now = performance.now();
  if (now - lastFlyCmdAt < 280) return;
  lastFlyCmdAt = now;

  // pointer capture 后 target 常变成 video，用坐标重新命中 HTML 卡片
  const hit = document
    .elementFromPoint(ev.clientX, ev.clientY)
    ?.closest?.('.poi-label') as HTMLElement | null;
  const poiId = hit?.dataset?.poiId || '';
  window.requestAnimationFrame(() => {
    if (poiId) {
      sendRaw({ cmd: 'flyToPoi', id: poiId });
      log('浏览器双击标签 → flyToPoi ' + poiId);
    } else {
      sendRaw({ cmd: 'flyToCursor' });
      log('浏览器双击 → flyToCursor');
    }
  });
}

function onPlayerPointerDown(ev: PointerEvent) {
  if (ev.button !== 0 && ev.button !== 2) return;
  const root = document.getElementById('player');
  const t = ev.target as HTMLElement | null;
  if (
    t?.closest?.('.poi-label') ||
    t?.closest?.('#asideShell') ||
    t?.closest?.('#consoleAside') ||
    t?.closest?.('#droneModal') ||
    t?.closest?.('#robotModal') ||
    t?.closest?.('#walkModal') ||
    t?.closest?.('#weatherModal') ||
    t?.closest?.('#settingsModal') ||
    t?.closest?.('#bigscreen')
  ) {
    anyButtonDownOnPlayer = false;
    return;
  }
  anyButtonDownOnPlayer = true;
  const video = root?.querySelector('video') as HTMLVideoElement | null;
  if (video && typeof video.setPointerCapture === 'function') {
    try {
      video.setPointerCapture(ev.pointerId);
    } catch {
      /* ignore */
    }
  }
}

function onWindowMouseUp(e: MouseEvent) {
  if ((e.button !== 0 && e.button !== 1 && e.button !== 2) || !anyButtonDownOnPlayer) {
    return;
  }
  anyButtonDownOnPlayer = false;
  const player = document.getElementById('player');
  // 画面外松开 / 任意键抬起：补发 LMB+MMB+RMB Up，清掉 UE/Slate 粘滞
  if (!player || !player.contains(e.target as Node)) {
    forceStreamerMouseUp();
  } else if (e.button === 2 || e.button === 1) {
    forceStreamerMouseUp();
  }
}

function onWindowBlurRelease() {
  anyButtonDownOnPlayer = false;
  forceStreamerMouseUp();
}

function onVisibilityRelease() {
  if (document.hidden) {
    anyButtonDownOnPlayer = false;
    forceStreamerMouseUp();
  }
}

function wirePlayerInput(root: HTMLElement) {
  if (playerInputWired) return;
  playerInputWired = true;

  root.addEventListener('dblclick', onPlayerDblClick, true);
  // 左键/右键拖拽都锁定指针，避免移出画面丢 MouseUp（粘滞 RMB → 旋转后无法平移）
  root.addEventListener('pointerdown', onPlayerPointerDown, true);
  window.addEventListener('mouseup', onWindowMouseUp, true);
  window.addEventListener('blur', onWindowBlurRelease);
  document.addEventListener('visibilitychange', onVisibilityRelease);
}

function sendRaw(descriptor: unknown): boolean {
  if (!streaming) {
    log('未连接：请先点「连接 / 重连」');
    printScene('err', '未连接：请先点「连接 / 重连」');
    alert('请先连接 Pixel Streaming');
    return false;
  }
  const ok = streaming.emitUIInteraction(descriptor as object | string);
  if (ok) {
    const label =
      typeof descriptor === 'object' && descriptor && 'actionType' in (descriptor as object)
        ? `Web → ${(descriptor as { actionType: string }).actionType}`
        : 'Web → SENT';
    printScene('out', label, descriptor);
    log('SENT → ' + JSON.stringify(descriptor));
  } else {
    printScene('err', 'SEND FAILED（DataChannel 未就绪：先点右侧画面）');
    log('SEND FAILED（DataChannel 未就绪：先点右侧画面）');
  }
  return ok;
}

const el = <T extends HTMLElement>(id: string) => document.getElementById(id) as T;

function utf8ToBase64(text: string): string {
  const bytes = new TextEncoder().encode(text);
  let bin = '';
  for (let i = 0; i < bytes.length; i++) bin += String.fromCharCode(bytes[i]!);
  return btoa(bin);
}

/** UTF-8 → 纯 ASCII 十六进制，像素流传中文最稳 */
function utf8ToHex(text: string): string {
  const bytes = new TextEncoder().encode(text);
  let hex = '';
  for (let i = 0; i < bytes.length; i++) {
    hex += bytes[i]!.toString(16).padStart(2, '0');
  }
  return hex;
}

/**
 * 从大屏 DEVICE_TREE 按中文 label 反查 deviceId / threeMeshName
 * （左侧栏只填中文时也能带上场景常用的英文网格名）
 */
function lookupDeviceTreeExtras(label: string): {
  deviceId?: string;
  meshName?: string;
  threeMeshName?: string;
} {
  const want = String(label || '').trim();
  if (!want) return {};
  const root = (window as unknown as { DEVICE_TREE?: unknown }).DEVICE_TREE;
  const stack: unknown[] = Array.isArray(root) ? [...root] : [];
  while (stack.length) {
    const n = stack.pop() as {
      label?: string;
      deviceId?: string;
      threeMeshName?: string;
      children?: unknown[];
    } | null;
    if (!n || typeof n !== 'object') continue;
    if (String(n.label || '').trim() === want) {
      const deviceId = String(n.deviceId || '').trim();
      const meshName = String(n.threeMeshName || '').trim();
      return {
        deviceId: deviceId || undefined,
        meshName: meshName || undefined,
        threeMeshName: meshName || undefined
      };
    }
    if (Array.isArray(n.children)) {
      for (const c of n.children) stack.push(c);
    }
  }
  return {};
}

/**
 * VIEW_CONTROL · FLY_TO（设备树 / 左侧栏同一入口）
 * 中文 label + deviceId + threeMeshName；左侧只填中文时自动查 DEVICE_TREE。
 */
function sendViewFlyTo(
  targetId: string,
  distance?: number,
  extra?: { deviceId?: string; meshName?: string; threeMeshName?: string }
): boolean {
  const tid = String(targetId || '').trim();
  const fromTree = lookupDeviceTreeExtras(tid);
  const deviceId = String(extra?.deviceId || fromTree.deviceId || '').trim();
  const meshName = String(
    extra?.meshName || extra?.threeMeshName || fromTree.meshName || fromTree.threeMeshName || ''
  ).trim();
  if (!tid && !deviceId && !meshName) {
    console.warn('[FLY_TO] empty targetId');
    return false;
  }
  const hasNonAscii = /[^\x00-\x7F]/.test(tid);
  const params: Record<string, unknown> = {
    viewType: 'FLY_TO',
    targetId: tid,
    targetIdHex: tid ? utf8ToHex(tid) : '',
    targetIdB64: tid ? utf8ToBase64(tid) : ''
  };
  if (deviceId) params.deviceId = deviceId;
  if (meshName) {
    params.meshName = meshName;
    params.threeMeshName = meshName;
  }
  if (distance != null && distance > 0) {
    params.distance = distance;
  }
  console.log('[FLY_TO]', {
    targetId: tid,
    deviceId,
    meshName,
    hasNonAscii,
    hexLen: String(params.targetIdHex).length,
    fromTree: !!(fromTree.deviceId || fromTree.meshName)
  });
  return sendAction('VIEW_CONTROL', params);
}

/** 把场景回传的业务 ID 同步到飞向 / 高亮 / 选中 / 拆解输入框 */
function applyBusinessTargetId(id: string, elementType?: string) {
  const tid = (id || '').trim();
  if (!tid) return;
  for (const field of ['vcTargetId', 'hlTargetId', 'selElementId', 'bmId', 'mdTargetId'] as const) {
    const input = document.getElementById(field) as HTMLInputElement | null;
    if (input) input.value = tid;
  }
  if (elementType) {
    const typeInput = document.getElementById('selElementType') as HTMLInputElement | null;
    if (typeInput) typeInput.value = elementType;
  }
}

function sendModelDisassemble(operateType: 'EXPLODE' | 'ASSEMBLE' | 'DISASSEMBLE' | 'RESET') {
  const targetId =
    (document.getElementById('mdTargetId') as HTMLInputElement | null)?.value.trim() ||
    'Unit_01';
  const distRaw = (document.getElementById('mdExplodeDist') as HTMLInputElement | null)?.value;
  const explodeDistance = Number(distRaw);
  sendAction('MODEL_DISASSEMBLE', {
    operateType,
    targetId,
    explodeDistance: Number.isFinite(explodeDistance) && explodeDistance > 0 ? explodeDistance : 120
  });
}

(document.getElementById('btnConnect') as HTMLButtonElement).onclick = connect;

(document.getElementById('btnToggleSceneHud') as HTMLButtonElement).onclick = () => {
  setSceneHudVisible(!sceneHudVisible);
};

// 页面加载即挂右上角（挂 body，不依赖 #player）
ensureViewDock();

(document.getElementById('btnSelect') as HTMLButtonElement).onclick = () =>
  sendAction('ELEMENT_SELECT', {
    elementType: el<HTMLInputElement>('selElementType').value.trim() || 'MAG_UNIT',
    elementId: el<HTMLInputElement>('selElementId').value.trim() || 'Unit_01'
  });
(document.getElementById('btnBookmark') as HTMLButtonElement).onclick = () =>
  sendAction('SCENE_BOOKMARK', {
    bookmarkType: 'JUMP',
    bookmarkId: el<HTMLInputElement>('bmId').value.trim() || '测点A'
  });
type DayNightMode = 'DAY' | 'NIGHT' | 'CUSTOM';
let weatherDayNight: DayNightMode = 'CUSTOM';

function bindWeatherSlider(rangeId: string, labelId: string) {
  const range = document.getElementById(rangeId) as HTMLInputElement | null;
  const label = document.getElementById(labelId) as HTMLElement | null;
  if (!range || !label) return;
  const sync = () => {
    const n = Number(range.value);
    label.textContent = Number.isInteger(n) ? String(n) : n.toFixed(2);
  };
  range.addEventListener('input', sync);
  sync();
}

bindWeatherSlider('weatherTod', 'weatherTodVal');
bindWeatherSlider('weatherRain', 'weatherRainVal');
bindWeatherSlider('weatherSnow', 'weatherSnowVal');
bindWeatherSlider('weatherFog', 'weatherFogVal');
bindWeatherSlider('weatherWind', 'weatherWindVal');
bindWeatherSlider('weatherThunder', 'weatherThunderVal');

function setWeatherDayNight(mode: DayNightMode) {
  weatherDayNight = mode;
  const tod = el<HTMLInputElement>('weatherTod');
  if (mode === 'DAY') {
    tod.value = '1200';
  } else if (mode === 'NIGHT') {
    tod.value = '2200';
  }
  tod.dispatchEvent(new Event('input'));
}

(document.getElementById('btnDay') as HTMLButtonElement).onclick = () => setWeatherDayNight('DAY');
(document.getElementById('btnNight') as HTMLButtonElement).onclick = () => setWeatherDayNight('NIGHT');
(document.getElementById('btnTodCustom') as HTMLButtonElement).onclick = () => {
  weatherDayNight = 'CUSTOM';
};
(document.getElementById('weatherTod') as HTMLInputElement).addEventListener('input', () => {
  weatherDayNight = 'CUSTOM';
});

/** Apply preset slider defaults when weather dropdown changes (still overridable). */
(document.getElementById('weatherVal') as HTMLSelectElement).onchange = () => {
  const preset = el<HTMLSelectElement>('weatherVal').value;
  const setRange = (id: string, v: number) => {
    const r = document.getElementById(id) as HTMLInputElement;
    r.value = String(v);
    r.dispatchEvent(new Event('input'));
  };
  if (preset === 'CLEAR') {
    setRange('weatherRain', 0);
    setRange('weatherSnow', 0);
    setRange('weatherFog', 0);
    setRange('weatherWind', 0.05);
    setRange('weatherThunder', 0);
  } else if (preset === 'CLOUDY') {
    setRange('weatherRain', 0);
    setRange('weatherSnow', 0);
    setRange('weatherFog', 0.15);
    setRange('weatherWind', 0.2);
    setRange('weatherThunder', 0);
  } else if (preset === 'RAIN') {
    setRange('weatherRain', 0.75);
    setRange('weatherSnow', 0);
    setRange('weatherFog', 0.35);
    setRange('weatherWind', 0.35);
    setRange('weatherThunder', 0.15);
  } else if (preset === 'SNOW') {
    setRange('weatherRain', 0);
    setRange('weatherSnow', 0.8);
    setRange('weatherFog', 0.4);
    setRange('weatherWind', 0.3);
    setRange('weatherThunder', 0);
  } else if (preset === 'FOG') {
    setRange('weatherRain', 0.05);
    setRange('weatherSnow', 0);
    setRange('weatherFog', 0.85);
    setRange('weatherWind', 0.1);
    setRange('weatherThunder', 0);
  } else if (preset === 'STORM') {
    setRange('weatherRain', 0.9);
    setRange('weatherSnow', 0);
    setRange('weatherFog', 0.45);
    setRange('weatherWind', 0.85);
    setRange('weatherThunder', 0.9);
  }
};

(document.getElementById('btnWeather') as HTMLButtonElement).onclick = () => {
  applyWeatherFromForm();
};

function applyWeatherFromForm(): boolean {
  const weather = el<HTMLSelectElement>('weatherVal').value || 'CUSTOM';
  const params: Record<string, unknown> = {
    extendType: 'WEATHER',
    dayNight: weatherDayNight,
    timeOfDay: Number(el<HTMLInputElement>('weatherTod').value) || 1200,
    rain: Number(el<HTMLInputElement>('weatherRain').value) || 0,
    snow: Number(el<HTMLInputElement>('weatherSnow').value) || 0,
    fog: Number(el<HTMLInputElement>('weatherFog').value) || 0,
    wind: Number(el<HTMLInputElement>('weatherWind').value) || 0,
    thunder: Number(el<HTMLInputElement>('weatherThunder').value) || 0,
    transitionSeconds: Number(el<HTMLInputElement>('weatherTransition').value) || 0
  };
  if (weather !== 'CUSTOM') {
    params.weather = weather;
  }
  return sendAction('SCENE_EXTEND', params);
}

function openWeatherModal() {
  const modal = document.getElementById('weatherModal');
  if (!modal) return;
  closeSettingsModal();
  closeDroneModal({ quiet: true });
  closeRobotModal({ quiet: true });
  closeWalkModal({ quiet: true });
  (window as Window & { closeFloorToolPanel?: () => void }).closeFloorToolPanel?.();
  modal.classList.add('is-open');
}
function closeWeatherModal() {
  document.getElementById('weatherModal')?.classList.remove('is-open');
}

document.getElementById('btnOpenWeatherAside')?.addEventListener('click', openWeatherModal);
document.getElementById('btnWeatherClose')?.addEventListener('click', closeWeatherModal);
document.addEventListener('keydown', (ev) => {
  if (ev.key === 'Escape') {
    closeSettingsModal();
    closeWeatherModal();
    closeDroneModal();
    closeRobotModal();
    closeWalkModal();
  }
});

document.querySelectorAll<HTMLButtonElement>('[data-wx-preset]').forEach((btn) => {
  btn.addEventListener('click', () => {
    const preset = btn.dataset.wxPreset;
    if (!preset) return;
    const sel = document.getElementById('weatherVal') as HTMLSelectElement | null;
    if (!sel) return;
    sel.value = preset;
    sel.dispatchEvent(new Event('change'));
    // 快速预设立即下发，避免只改表单不发送
    applyWeatherFromForm();
  });
});

// ---------- 无人机巡视右侧栏 ----------
let dronePreviewRaf = 0;
let droneFrustumOn = true;
let droneCamOn = true;
let droneVisionMode: 'VISIBLE' | 'THERMAL' | 'INFRARED' | 'ULTRAVIOLET' = 'VISIBLE';
let dronePatrolView: 'FREE' | 'BIRDEYE' | 'FOLLOW' | 'FPV' = 'FREE';
let droneFrameImg: HTMLImageElement | null = null;
let droneFramePending = false;

const droneVisionLabels: Record<typeof droneVisionMode, string> = {
  VISIBLE: '可见光',
  THERMAL: '热成像',
  ULTRAVIOLET: '紫外',
  INFRARED: '红外'
};

const droneViewLabels: Record<typeof dronePatrolView, string> = {
  FREE: '自由轨道',
  BIRDEYE: '鸟瞰模式',
  FOLLOW: '跟随模式',
  FPV: '机载第一人称'
};

function sendDronePath(operateType: string, extra: Record<string, unknown> = {}): boolean {
  const op = operateType.toUpperCase();
  const base: Record<string, unknown> = {
    pathType: 'UAV',
    operateType,
    showPaths: true,
    showAgents: true,
    showFrustum: droneFrustumOn,
    visionMode: droneVisionMode
  };
  // 飞行/暂停/归位不附带 droneView，避免误开关机载推流
  if (op === 'DRONE_VIEW' || op === 'VISION_MODE' || op === 'VISION' || op === 'SHOW_SCENE' || op === 'FRUSTUM' || op === 'VIEW_MODE') {
    base.droneView = droneCamOn;
  }
  return sendAction('PATH_RENDER', { ...base, ...extra });
}

const ROBOT_PATH_ID = 'Path_Robot_01';
let robotPreviewRaf = 0;
let robotFrustumOn = true;
let robotCamOn = true;
let robotVisionMode: typeof droneVisionMode = 'VISIBLE';
let robotPatrolView: typeof dronePatrolView = 'FREE';
let robotPreviewObjectUrl = '';

function sendRobotPath(operateType: string, extra: Record<string, unknown> = {}): boolean {
  const op = operateType.toUpperCase();
  const base: Record<string, unknown> = {
    pathType: 'ROBOT',
    pathId: ROBOT_PATH_ID,
    operateType,
    showPaths: true,
    showAgents: true,
    showFrustum: robotFrustumOn,
    visionMode: robotVisionMode
  };
  if (op === 'DRONE_VIEW' || op === 'VISION_MODE' || op === 'VISION' || op === 'SHOW_SCENE' || op === 'FRUSTUM' || op === 'VIEW_MODE') {
    base.droneView = robotCamOn;
  }
  return sendAction('PATH_RENDER', { ...base, ...extra });
}

function setRobotStatus(text: string) {
  const elStatus = document.getElementById('robotStatus');
  if (elStatus) elStatus.textContent = text;
}

function setRobotPreviewHint(text: string) {
  const hint = document.getElementById('robotPreviewHint');
  if (hint) hint.textContent = text;
}

function syncRobotVisionUi() {
  document.querySelectorAll('#robotVisionModes button[data-vision]').forEach((btn) => {
    const el = btn as HTMLButtonElement;
    const mode = String(el.dataset.vision || '').toUpperCase();
    el.classList.toggle('is-on', mode === robotVisionMode);
  });
  const tag = document.querySelector('#robotPreview .pv-tag');
  if (tag) tag.textContent = `ROBOT · ${droneVisionLabels[robotVisionMode]}`;
}

function syncRobotViewModeUi() {
  document.querySelectorAll('#robotViewModes button[data-view]').forEach((btn) => {
    const el = btn as HTMLButtonElement;
    el.classList.toggle('is-on', String(el.dataset.view || '').toUpperCase() === robotPatrolView);
  });
}

function syncRobotToggleUi() {
  const fr = document.getElementById('btnRobotFrustum');
  const cam = document.getElementById('btnRobotCam');
  if (fr) {
    fr.classList.toggle('is-on', robotFrustumOn);
    fr.textContent = robotFrustumOn ? '关闭视锥体' : '开启视锥体';
    fr.dataset.on = robotFrustumOn ? '1' : '0';
  }
  if (cam) {
    cam.classList.toggle('is-on', robotCamOn);
    cam.textContent = robotCamOn ? '关闭车载视角' : '开启车载视角';
    cam.dataset.on = robotCamOn ? '1' : '0';
  }
  syncRobotVisionUi();
  syncRobotViewModeUi();
  const wrap = document.getElementById('robotPreview');
  if (!robotCamOn) {
    wrap?.classList.remove('has-feed');
    setRobotPreviewHint('车载视角已关闭 · 点击「开启车载视角」同步视区内画面');
  } else {
    setRobotPreviewHint(
      `车载视角已开 · 等待画面（${droneVisionLabels[robotVisionMode]}）。PathId=${ROBOT_PATH_ID}`
    );
  }
}

function revokeRobotPreviewObjectUrl() {
  if (robotPreviewObjectUrl) {
    URL.revokeObjectURL(robotPreviewObjectUrl);
    robotPreviewObjectUrl = '';
  }
}

function paintRobotPreviewFrame(b64OrDataUrl: string, mime = 'image/jpeg') {
  const wrap = document.getElementById('robotPreview');
  const img = document.getElementById('robotPreviewImg') as HTMLImageElement | null;
  if (!wrap || !img) return;
  let raw = b64OrDataUrl.trim();
  const comma = raw.indexOf(',');
  if (raw.startsWith('data:') && comma > 0) {
    raw = raw.slice(comma + 1);
  }
  try {
    const bin = atob(raw);
    const bytes = new Uint8Array(bin.length);
    for (let i = 0; i < bin.length; i++) bytes[i] = bin.charCodeAt(i);
    revokeRobotPreviewObjectUrl();
    robotPreviewObjectUrl = URL.createObjectURL(new Blob([bytes], { type: mime }));
    img.onload = () => {
      wrap.classList.add('has-feed');
      (window as unknown as { __robotMarkFrame?: () => void }).__robotMarkFrame?.();
    };
    img.onerror = () => setRobotPreviewHint('车载帧解码失败');
    img.src = robotPreviewObjectUrl;
  } catch {
    setRobotPreviewHint('车载帧解析失败');
  }
}

function stopRobotPreviewLoop() {
  if (robotPreviewRaf) {
    cancelAnimationFrame(robotPreviewRaf);
    robotPreviewRaf = 0;
  }
}

function startRobotPreviewLoop() {
  stopRobotPreviewLoop();
  let lastFrameAt = Date.now();
  (window as unknown as { __robotMarkFrame?: () => void }).__robotMarkFrame = () => {
    lastFrameAt = Date.now();
  };
  const tick = () => {
    if (!document.getElementById('robotModal')?.classList.contains('is-open') || !robotCamOn) {
      robotPreviewRaf = 0;
      return;
    }
    if (Date.now() - lastFrameAt > 4000) {
      setRobotPreviewHint('等待车载推流帧…');
    }
    robotPreviewRaf = requestAnimationFrame(tick);
  };
  robotPreviewRaf = requestAnimationFrame(tick);
}

function restoreRightColIfNoPatrol() {
  if (
    document.getElementById('droneModal')?.classList.contains('is-open')
    || document.getElementById('robotModal')?.classList.contains('is-open')
    || document.getElementById('walkModal')?.classList.contains('is-open')
  ) {
    return;
  }
  document.querySelectorAll('#bigscreen .right-col2').forEach((el) => {
    (el as HTMLElement).style.visibility = '';
    (el as HTMLElement).style.pointerEvents = '';
  });
}

function hideRightCol2ForPatrol() {
  document.querySelectorAll('#bigscreen .right-col2').forEach((el) => {
    (el as HTMLElement).style.visibility = 'hidden';
    (el as HTMLElement).style.pointerEvents = 'none';
  });
}

/** 把巡视面板挂到大屏右侧栏位置，保证可点、盖住隐蔽工程栏 */
function dockPatrolPanel(modal: HTMLElement) {
  const stage = document.querySelector('#bigscreen #stage') as HTMLElement | null;
  if (stage && modal.parentElement !== stage) {
    stage.appendChild(modal);
  }
  modal.classList.add('is-open');
  modal.style.display = 'block';
  modal.style.pointerEvents = 'auto';
  modal.style.zIndex = '30';
  hideRightCol2ForPatrol();
}

function undockPatrolPanel(id: string) {
  const modal = document.getElementById(id);
  if (!modal) return;
  modal.classList.remove('is-open');
  modal.style.display = '';
  modal.style.pointerEvents = '';
}

function switchPatrolMode(mode?: string) {
  const m = String(mode || '').trim().toUpperCase();
  if (m === 'ROBOT') {
    openRobotModal();
    return;
  }
  if (m === 'WALK' || m === 'PERSON' || m === 'HUMAN') {
    openWalkModal();
    return;
  }
  openDroneModal();
}

function closeRobotModal(opts?: { quiet?: boolean }) {
  undockPatrolPanel('robotModal');
  stopRobotPreviewLoop();
  robotCamOn = false;
  syncRobotToggleUi();
  restoreRightColIfNoPatrol();
  if (!opts?.quiet && streaming) {
    sendRobotPath('VIEW_MODE', { viewMode: 'FREE' });
    sendRobotPath('HIDE_SCENE', { droneView: false, showPaths: false, showAgents: false });
  }
}

function openRobotModal() {
  closeSettingsModal();
  closeWeatherModal();
  closeDroneModal({ quiet: true });
  closeWalkModal({ quiet: true });
  const modal = document.getElementById('robotModal');
  if (!modal) {
    console.warn('[patrol] missing #robotModal');
    return;
  }
  dockPatrolPanel(modal);
  robotFrustumOn = true;
  robotCamOn = true;
  robotVisionMode = 'VISIBLE';
  robotPatrolView = 'FREE';
  syncRobotToggleUi();
  const ok = sendRobotPath('SHOW_SCENE', {
    autoPlay: false,
    droneView: true,
    showFrustum: true,
    visionMode: 'VISIBLE',
    pathId: ROBOT_PATH_ID
  });
  if (ok) {
    sendRobotPath('DRONE_VIEW', { droneView: true });
    sendRobotPath('VISION_MODE', { visionMode: 'VISIBLE', droneView: true });
    sendRobotPath('VIEW_MODE', { viewMode: 'FREE' });
  }
  setRobotStatus(
    ok
      ? `状态：已显示 ${ROBOT_PATH_ID} · 车载预览开 · 可切换视觉/视角 · 点击「行驶」`
      : '状态：未连接像素流，无法下发'
  );
  startRobotPreviewLoop();
}

const WALK_PATH_ID = 'Path_Walk_01';
let walkPreviewRaf = 0;
let walkFrustumOn = true;
let walkCamOn = true;
let walkVisionMode: typeof droneVisionMode = 'VISIBLE';
let walkPatrolView: typeof dronePatrolView = 'FREE';
let walkPreviewObjectUrl = '';

function sendWalkPath(operateType: string, extra: Record<string, unknown> = {}): boolean {
  const op = operateType.toUpperCase();
  const base: Record<string, unknown> = {
    pathType: 'WALK',
    pathId: WALK_PATH_ID,
    operateType,
    showPaths: true,
    showAgents: true,
    showFrustum: walkFrustumOn,
    visionMode: walkVisionMode
  };
  if (op === 'DRONE_VIEW' || op === 'VISION_MODE' || op === 'VISION' || op === 'SHOW_SCENE' || op === 'FRUSTUM' || op === 'VIEW_MODE') {
    base.droneView = walkCamOn;
  }
  return sendAction('PATH_RENDER', { ...base, ...extra });
}

function setWalkStatus(text: string) {
  const elStatus = document.getElementById('walkStatus');
  if (elStatus) elStatus.textContent = text;
}

function setWalkPreviewHint(text: string) {
  const hint = document.getElementById('walkPreviewHint');
  if (hint) hint.textContent = text;
}

function syncWalkVisionUi() {
  document.querySelectorAll('#walkVisionModes button[data-vision]').forEach((btn) => {
    const el = btn as HTMLButtonElement;
    const mode = String(el.dataset.vision || '').toUpperCase();
    el.classList.toggle('is-on', mode === walkVisionMode);
  });
  const tag = document.querySelector('#walkPreview .pv-tag');
  if (tag) tag.textContent = `WALK · ${droneVisionLabels[walkVisionMode]}`;
}

function syncWalkViewModeUi() {
  document.querySelectorAll('#walkViewModes button[data-view]').forEach((btn) => {
    const el = btn as HTMLButtonElement;
    el.classList.toggle('is-on', String(el.dataset.view || '').toUpperCase() === walkPatrolView);
  });
}

function syncWalkToggleUi() {
  const fr = document.getElementById('btnWalkFrustum');
  const cam = document.getElementById('btnWalkCam');
  if (fr) {
    fr.classList.toggle('is-on', walkFrustumOn);
    fr.textContent = walkFrustumOn ? '关闭视锥体' : '开启视锥体';
    fr.dataset.on = walkFrustumOn ? '1' : '0';
  }
  if (cam) {
    cam.classList.toggle('is-on', walkCamOn);
    cam.textContent = walkCamOn ? '关闭跟随视角' : '开启跟随视角';
    cam.dataset.on = walkCamOn ? '1' : '0';
  }
  syncWalkVisionUi();
  syncWalkViewModeUi();
  const wrap = document.getElementById('walkPreview');
  if (!walkCamOn) {
    wrap?.classList.remove('has-feed');
    setWalkPreviewHint('跟随视角已关闭 · 点击「开启跟随视角」同步视区内画面');
  } else {
    setWalkPreviewHint(
      `跟随视角已开 · 等待画面（${droneVisionLabels[walkVisionMode]}）。PathId=${WALK_PATH_ID}`
    );
  }
}

function revokeWalkPreviewObjectUrl() {
  if (walkPreviewObjectUrl) {
    URL.revokeObjectURL(walkPreviewObjectUrl);
    walkPreviewObjectUrl = '';
  }
}

function paintWalkPreviewFrame(b64OrDataUrl: string, mime = 'image/jpeg') {
  const wrap = document.getElementById('walkPreview');
  const img = document.getElementById('walkPreviewImg') as HTMLImageElement | null;
  if (!wrap || !img) return;
  let raw = b64OrDataUrl.trim();
  const comma = raw.indexOf(',');
  if (raw.startsWith('data:') && comma > 0) {
    raw = raw.slice(comma + 1);
  }
  try {
    const bin = atob(raw);
    const bytes = new Uint8Array(bin.length);
    for (let i = 0; i < bin.length; i++) bytes[i] = bin.charCodeAt(i);
    revokeWalkPreviewObjectUrl();
    walkPreviewObjectUrl = URL.createObjectURL(new Blob([bytes], { type: mime }));
    img.onload = () => {
      wrap.classList.add('has-feed');
      (window as unknown as { __walkMarkFrame?: () => void }).__walkMarkFrame?.();
    };
    img.onerror = () => setWalkPreviewHint('跟随帧解码失败');
    img.src = walkPreviewObjectUrl;
  } catch {
    setWalkPreviewHint('跟随帧解析失败');
  }
}

function stopWalkPreviewLoop() {
  if (walkPreviewRaf) {
    cancelAnimationFrame(walkPreviewRaf);
    walkPreviewRaf = 0;
  }
}

function startWalkPreviewLoop() {
  stopWalkPreviewLoop();
  let lastFrameAt = Date.now();
  (window as unknown as { __walkMarkFrame?: () => void }).__walkMarkFrame = () => {
    lastFrameAt = Date.now();
  };
  const tick = () => {
    if (!document.getElementById('walkModal')?.classList.contains('is-open') || !walkCamOn) {
      walkPreviewRaf = 0;
      return;
    }
    if (Date.now() - lastFrameAt > 4000) {
      setWalkPreviewHint('等待跟随推流帧…');
    }
    walkPreviewRaf = requestAnimationFrame(tick);
  };
  walkPreviewRaf = requestAnimationFrame(tick);
}

function closeWalkModal(opts?: { quiet?: boolean }) {
  undockPatrolPanel('walkModal');
  stopWalkPreviewLoop();
  walkCamOn = false;
  syncWalkToggleUi();
  restoreRightColIfNoPatrol();
  if (!opts?.quiet && streaming) {
    sendWalkPath('VIEW_MODE', { viewMode: 'FREE' });
    sendWalkPath('HIDE_SCENE', { droneView: false, showPaths: false, showAgents: false });
  }
}

function resetPatrolPanels() {
  closeDroneModal({ quiet: true });
  closeRobotModal({ quiet: true });
  closeWalkModal({ quiet: true });
}

function openWalkModal() {
  closeSettingsModal();
  closeWeatherModal();
  closeDroneModal({ quiet: true });
  closeRobotModal({ quiet: true });
  const modal = document.getElementById('walkModal');
  if (!modal) {
    console.warn('[patrol] missing #walkModal');
    return;
  }
  dockPatrolPanel(modal);
  walkFrustumOn = true;
  walkCamOn = true;
  walkVisionMode = 'VISIBLE';
  walkPatrolView = 'FREE';
  syncWalkToggleUi();
  const ok = sendWalkPath('SHOW_SCENE', {
    autoPlay: false,
    droneView: true,
    showFrustum: true,
    visionMode: 'VISIBLE',
    pathId: WALK_PATH_ID
  });
  if (ok) {
    sendWalkPath('DRONE_VIEW', { droneView: true });
    sendWalkPath('VISION_MODE', { visionMode: 'VISIBLE', droneView: true });
    sendWalkPath('VIEW_MODE', { viewMode: 'FREE' });
  }
  setWalkStatus(
    ok
      ? `状态：已显示 ${WALK_PATH_ID} · 跟随预览开 · 可切换视觉/视角 · 点击「漫游」`
      : '状态：未连接像素流，无法下发'
  );
  startWalkPreviewLoop();
}

function setDroneStatus(text: string) {
  const elStatus = document.getElementById('droneStatus');
  if (elStatus) elStatus.textContent = text;
}

function setDronePreviewHint(text: string) {
  const hint = document.getElementById('dronePreviewHint');
  if (hint) hint.textContent = text;
}

function syncDroneVisionUi() {
  document.querySelectorAll('#droneVisionModes button[data-vision]').forEach((btn) => {
    const el = btn as HTMLButtonElement;
    const mode = String(el.dataset.vision || '').toUpperCase();
    el.classList.toggle('is-on', mode === droneVisionMode);
  });
  const tag = document.querySelector('#dronePreview .pv-tag');
  if (tag) tag.textContent = `UAV · ${droneVisionLabels[droneVisionMode]}`;
}

function syncDroneViewModeUi() {
  document.querySelectorAll('#droneViewModes button[data-view]').forEach((btn) => {
    const el = btn as HTMLButtonElement;
    el.classList.toggle('is-on', String(el.dataset.view || '').toUpperCase() === dronePatrolView);
  });
}

function syncDroneToggleUi() {
  const fr = document.getElementById('btnDroneFrustum');
  const cam = document.getElementById('btnDroneCam');
  if (fr) {
    fr.classList.toggle('is-on', droneFrustumOn);
    // 文案表示「下一步操作」，避免「开」状态下再点变成关却无提示
    fr.textContent = droneFrustumOn ? '关闭视锥体' : '开启视锥体';
    fr.dataset.on = droneFrustumOn ? '1' : '0';
  }
  if (cam) {
    cam.classList.toggle('is-on', droneCamOn);
    cam.textContent = droneCamOn ? '关闭机载视角' : '开启机载视角';
    cam.dataset.on = droneCamOn ? '1' : '0';
  }
  syncDroneVisionUi();
  syncDroneViewModeUi();
  const wrap = document.getElementById('dronePreview');
  if (!droneCamOn) {
    wrap?.classList.remove('has-feed');
    setDronePreviewHint('机载视角已关闭 · 点击「开启机载视角」同步视区内画面');
  } else {
    setDronePreviewHint(
      `机载视角已开 · 等待画面（${droneVisionLabels[droneVisionMode]}）。若无图请看 UE 日志：需有 bind Send / EnsureTransport OK，且无 SendToWeb DROPPED`
    );
  }
}

function stopDronePreviewLoop() {
  if (dronePreviewRaf) {
    cancelAnimationFrame(dronePreviewRaf);
    dronePreviewRaf = 0;
  }
}

let dronePreviewObjectUrl = '';

function revokeDronePreviewObjectUrl() {
  if (dronePreviewObjectUrl) {
    URL.revokeObjectURL(dronePreviewObjectUrl);
    dronePreviewObjectUrl = '';
  }
}

/** 用 Blob URL 显示机载帧，避免 data:URL + 坏 JPEG/截断 base64 导致 <img> 破图 */
function paintDronePreviewFrame(b64OrDataUrl: string, mime = 'image/jpeg') {
  const wrap = document.getElementById('dronePreview');
  const img = document.getElementById('dronePreviewImg') as HTMLImageElement | null;
  if (!wrap || !droneCamOn || !img) return;

  // 限频：避免 Blob/atob 把主线程打满导致整页卡死
  const now = Date.now();
  const w = window as unknown as { __dronePaintAt?: number };
  if (w.__dronePaintAt && now - w.__dronePaintAt < 200) return;
  w.__dronePaintAt = now;

  let b64 = b64OrDataUrl;
  const dataPrefix = /^data:[^;]+;base64,/i;
  if (dataPrefix.test(b64)) {
    b64 = b64.replace(dataPrefix, '');
  }
  b64 = b64.replace(/\s+/g, '');
  if (!b64 || b64.length < 32) {
    console.warn('[drone] empty/short base64', b64.length);
    return;
  }

  let bytes: Uint8Array;
  try {
    const bin = atob(b64);
    bytes = new Uint8Array(bin.length);
    for (let i = 0; i < bin.length; i++) bytes[i] = bin.charCodeAt(i);
  } catch (err) {
    console.warn('[drone] atob failed', err);
    setDronePreviewHint('机载帧 base64 无效（可能被 DataChannel 截断）');
    return;
  }

  const isJpeg = mime.includes('jpeg') || mime.includes('jpg');
  if (isJpeg && (bytes[0] !== 0xff || bytes[1] !== 0xd8)) {
    console.warn('[drone] not JPEG SOI', bytes[0], bytes[1], 'len=', bytes.length);
    setDronePreviewHint('机载帧不是合法 JPEG，已丢弃');
    return;
  }

  revokeDronePreviewObjectUrl();
  const blob = new Blob([bytes], { type: isJpeg ? 'image/jpeg' : mime });
  const url = URL.createObjectURL(blob);
  dronePreviewObjectUrl = url;
  img.onload = () => {
    wrap.classList.add('has-feed');
    (window as unknown as { __droneMarkFrame?: () => void }).__droneMarkFrame?.();
  };
  img.onerror = () => {
    console.warn('[drone] <img> decode failed, bytes=', bytes.length);
    setDronePreviewHint('机载画面解码失败');
    revokeDronePreviewObjectUrl();
  };
  img.src = url;
}

function startDronePreviewLoop() {
  stopDronePreviewLoop();
  // 机载画面优先用 UE 推送的 PATH_DRONE_FRAME；无帧时回退裁切主视频（兼容旧 DLL）
  const canvas = document.getElementById('dronePreviewCanvas') as HTMLCanvasElement | null;
  const wrap = document.getElementById('dronePreview');
  if (!canvas || !wrap) return;
  const ctx = canvas.getContext('2d');
  if (!ctx) return;

  let lastFrameAt = 0;
  const tick = () => {
    const modal = document.getElementById('droneModal');
    if (!modal?.classList.contains('is-open')) {
      dronePreviewRaf = 0;
      return;
    }
    const w = Math.max(1, wrap.clientWidth);
    const h = Math.max(1, Math.round((w * 9) / 16));
    if (canvas.width !== w || canvas.height !== h) {
      canvas.width = w;
      canvas.height = h;
    }

    // 有 UE 机载帧时不裁切主视频（避免盖住真正的 PATH_DRONE_FRAME）
    const hasUeFrame = droneCamOn && Date.now() - lastFrameAt < 2500;
    if (!droneCamOn) {
      wrap.classList.remove('has-feed');
    } else if (!hasUeFrame) {
      // 仅在尚未收到 UE 帧时短暂回退主视频，收到帧后由 paintDronePreviewFrame 接管
      if (!wrap.classList.contains('has-feed')) {
        const video = document.querySelector('#player video') as HTMLVideoElement | null;
        if (video && video.readyState >= 2 && video.videoWidth > 0) {
          const targetRatio = 16 / 9;
          const vr = video.videoWidth / video.videoHeight;
          let sx = 0;
          let sy = 0;
          let sw = video.videoWidth;
          let sh = video.videoHeight;
          if (vr > targetRatio) {
            sw = video.videoHeight * targetRatio;
            sx = (video.videoWidth - sw) / 2;
          } else {
            sh = video.videoWidth / targetRatio;
            sy = (video.videoHeight - sh) / 2;
          }
          ctx.fillStyle = '#050b12';
          ctx.fillRect(0, 0, w, h);
          ctx.filter =
            droneVisionMode === 'THERMAL'
              ? 'grayscale(0.35) contrast(1.35) sepia(0.85) hue-rotate(-35deg) saturate(2.2)'
              : droneVisionMode === 'INFRARED'
                ? 'grayscale(1) contrast(1.4) brightness(1.05) sepia(1) hue-rotate(70deg) saturate(3)'
                : droneVisionMode === 'ULTRAVIOLET'
                  ? 'contrast(1.35) saturate(1.8) hue-rotate(220deg) brightness(1.05)'
                  : 'none';
          ctx.drawImage(video, sx, sy, sw, sh, 0, 0, w, h);
          ctx.filter = 'none';
        }
      }
    }
    dronePreviewRaf = requestAnimationFrame(tick);
  };

  // 暴露给帧回调刷新时间戳
  (window as unknown as { __droneMarkFrame?: () => void }).__droneMarkFrame = () => {
    lastFrameAt = Date.now();
  };

  dronePreviewRaf = requestAnimationFrame(tick);
}

function openDroneModal() {
  closeSettingsModal();
  closeWeatherModal();
  closeRobotModal({ quiet: true });
  closeWalkModal({ quiet: true });
  const modal = document.getElementById('droneModal');
  if (!modal) {
    console.warn('[patrol] missing #droneModal');
    return;
  }
  dockPatrolPanel(modal);
  droneFrustumOn = true;
  // 先显示航线/机体并飞向包围盒；机载推流默认开但已去掉 Flush，避免拖拽卡死
  droneCamOn = true;
  droneVisionMode = 'VISIBLE';
  dronePatrolView = 'FREE';
  syncDroneToggleUi();
  const ok = sendDronePath('SHOW_SCENE', {
    autoPlay: false,
    droneView: true,
    showFrustum: true,
    visionMode: 'VISIBLE'
  });
  if (ok) {
    sendDronePath('DRONE_VIEW', { droneView: true });
    sendDronePath('VISION_MODE', { visionMode: 'VISIBLE', droneView: true });
    sendDronePath('VIEW_MODE', { viewMode: 'FREE' });
  }
  setDroneStatus(
    ok
      ? '状态：已显示航线 · 机载预览开 · 视区内画面（可见光）· 可切换热/红外/紫外'
      : '状态：未连接像素流，无法下发'
  );
  startDronePreviewLoop();
}

function closeDroneModal(opts?: { quiet?: boolean }) {
  undockPatrolPanel('droneModal');
  stopDronePreviewLoop();
  droneCamOn = false;
  syncDroneToggleUi();
  (window as Window & { restorePatrolPanelSearch?: () => void }).restorePatrolPanelSearch?.();
  restoreRightColIfNoPatrol();
  if (!opts?.quiet && streaming) {
    sendDronePath('VIEW_MODE', { viewMode: 'FREE' });
    sendDronePath('HIDE_SCENE', { droneView: false, showPaths: false, showAgents: false });
  }
}

document.getElementById('btnDroneClose')?.addEventListener('click', closeDroneModal);
document.getElementById('btnDronePlay')?.addEventListener('click', () => {
  const ok = sendDronePath('PLAY');
  setDroneStatus(ok ? '状态：已下发「飞行」→ 无人机沿线巡视' : '状态：发送失败（请先连接像素流）');
});
document.getElementById('btnDronePause')?.addEventListener('click', () => {
  const ok = sendDronePath('PAUSE');
  setDroneStatus(ok ? '状态：已下发「暂停」→ 无人机悬停' : '状态：发送失败（请先连接像素流）');
});
document.getElementById('btnDroneHome')?.addEventListener('click', () => {
  const ok = sendDronePath('HOME');
  setDroneStatus(ok ? '状态：已下发「归位」→ 返回起飞点' : '状态：发送失败（请先连接像素流）');
});
document.getElementById('btnDroneFrustum')?.addEventListener('click', () => {
  droneFrustumOn = !droneFrustumOn;
  syncDroneToggleUi();
  sendDronePath('FRUSTUM', { showFrustum: droneFrustumOn });
  setDroneStatus(droneFrustumOn ? '状态：视锥体已显示' : '状态：视锥体已隐藏');
});
document.getElementById('btnDroneCam')?.addEventListener('click', () => {
  const next = !droneCamOn;
  droneCamOn = next;
  syncDroneToggleUi();
  const ok = sendDronePath('DRONE_VIEW', { droneView: next });
  if (!ok) {
    droneCamOn = !next;
    syncDroneToggleUi();
    setDroneStatus('状态：发送失败（请先连接像素流）');
    return;
  }
  if (next) {
    sendDronePath('VISION_MODE', { visionMode: droneVisionMode, droneView: true });
    setDroneStatus(`状态：已开启机载视角 · ${droneVisionLabels[droneVisionMode]} · 等待 UE 回执`);
    startDronePreviewLoop();
  } else {
    setDroneStatus('状态：已下发关闭机载视角 · 等待 UE 回执');
    document.getElementById('dronePreview')?.classList.remove('has-feed');
    stopDronePreviewLoop();
  }
});

document.getElementById('droneVisionModes')?.addEventListener('click', (ev) => {
  const btn = (ev.target as HTMLElement | null)?.closest('button[data-vision]') as HTMLButtonElement | null;
  if (!btn) return;
  const mode = String(btn.dataset.vision || '').toUpperCase() as typeof droneVisionMode;
  if (!droneVisionLabels[mode]) return;
  droneVisionMode = mode;
  syncDroneVisionUi();
  if (!droneCamOn) {
    droneCamOn = true;
    syncDroneToggleUi();
    sendDronePath('DRONE_VIEW', { droneView: true });
  }
  const ok = sendDronePath('VISION_MODE', { visionMode: droneVisionMode, droneView: true });
  setDroneStatus(
    ok
      ? `状态：视觉模式 → ${droneVisionLabels[droneVisionMode]}（仅小窗）`
      : '状态：发送失败（请先连接像素流）'
  );
});

document.getElementById('droneViewModes')?.addEventListener('click', (ev) => {
  const btn = (ev.target as HTMLElement | null)?.closest('button[data-view]') as HTMLButtonElement | null;
  if (!btn) return;
  const mode = String(btn.dataset.view || '').toUpperCase() as typeof dronePatrolView;
  if (!droneViewLabels[mode]) return;
  dronePatrolView = mode;
  syncDroneViewModeUi();
  const ok = sendDronePath('VIEW_MODE', { viewMode: mode });
  setDroneStatus(
    ok ? `状态：主场景视角 → ${droneViewLabels[mode]}` : '状态：发送失败（请先连接像素流）'
  );
});

/** 阻止巡视面板事件冒泡到 #player（避免视频 pointer capture 吞掉点击） */
function wireDroneModalControls() {
  const modal = document.getElementById('droneModal');
  if (!modal || modal.dataset.wired === '1') return;
  modal.dataset.wired = '1';
  for (const type of ['pointerdown', 'mousedown', 'mouseup', 'click', 'dblclick'] as const) {
    modal.addEventListener(
      type,
      (ev) => {
        ev.stopPropagation();
      },
      false
    );
  }
}
wireDroneModalControls();

document.getElementById('btnRobotClose')?.addEventListener('click', closeRobotModal);
document.getElementById('btnRobotPlay')?.addEventListener('click', () => {
  const ok = sendRobotPath('PLAY');
  setRobotStatus(ok ? '状态：已下发「行驶」→ 机器人沿线巡视' : '状态：发送失败（请先连接像素流）');
});
document.getElementById('btnRobotPause')?.addEventListener('click', () => {
  const ok = sendRobotPath('PAUSE');
  setRobotStatus(ok ? '状态：已下发「暂停」→ 机器人停驶' : '状态：发送失败（请先连接像素流）');
});
document.getElementById('btnRobotHome')?.addEventListener('click', () => {
  const ok = sendRobotPath('HOME');
  setRobotStatus(ok ? '状态：已下发「归位」→ 返回起点' : '状态：发送失败（请先连接像素流）');
});
document.getElementById('btnRobotFrustum')?.addEventListener('click', () => {
  robotFrustumOn = !robotFrustumOn;
  syncRobotToggleUi();
  sendRobotPath('FRUSTUM', { showFrustum: robotFrustumOn });
  setRobotStatus(robotFrustumOn ? '状态：视锥体已显示' : '状态：视锥体已隐藏');
});
document.getElementById('btnRobotCam')?.addEventListener('click', () => {
  const next = !robotCamOn;
  robotCamOn = next;
  syncRobotToggleUi();
  const ok = sendRobotPath('DRONE_VIEW', { droneView: next });
  if (!ok) {
    robotCamOn = !next;
    syncRobotToggleUi();
    setRobotStatus('状态：发送失败（请先连接像素流）');
    return;
  }
  if (next) {
    sendRobotPath('VISION_MODE', { visionMode: robotVisionMode, droneView: true });
    setRobotStatus(`状态：已开启车载视角 · ${droneVisionLabels[robotVisionMode]} · 等待 UE 回执`);
    startRobotPreviewLoop();
  } else {
    setRobotStatus('状态：已下发关闭车载视角 · 等待 UE 回执');
    document.getElementById('robotPreview')?.classList.remove('has-feed');
    stopRobotPreviewLoop();
  }
});

document.getElementById('robotVisionModes')?.addEventListener('click', (ev) => {
  const btn = (ev.target as HTMLElement | null)?.closest('button[data-vision]') as HTMLButtonElement | null;
  if (!btn) return;
  const mode = String(btn.dataset.vision || '').toUpperCase() as typeof robotVisionMode;
  if (!droneVisionLabels[mode]) return;
  robotVisionMode = mode;
  syncRobotVisionUi();
  if (!robotCamOn) {
    robotCamOn = true;
    syncRobotToggleUi();
    sendRobotPath('DRONE_VIEW', { droneView: true });
  }
  const ok = sendRobotPath('VISION_MODE', { visionMode: robotVisionMode, droneView: true });
  setRobotStatus(
    ok
      ? `状态：视觉模式 → ${droneVisionLabels[robotVisionMode]}（仅小窗）`
      : '状态：发送失败（请先连接像素流）'
  );
});

document.getElementById('robotViewModes')?.addEventListener('click', (ev) => {
  const btn = (ev.target as HTMLElement | null)?.closest('button[data-view]') as HTMLButtonElement | null;
  if (!btn) return;
  const mode = String(btn.dataset.view || '').toUpperCase() as typeof robotPatrolView;
  if (!droneViewLabels[mode]) return;
  robotPatrolView = mode;
  syncRobotViewModeUi();
  const ok = sendRobotPath('VIEW_MODE', { viewMode: mode });
  const viewLabel = mode === 'FPV' ? '车载第一人称' : droneViewLabels[mode];
  setRobotStatus(
    ok ? `状态：主场景视角 → ${viewLabel}` : '状态：发送失败（请先连接像素流）'
  );
});

function wireRobotModalControls() {
  const modal = document.getElementById('robotModal');
  if (!modal || modal.dataset.wired === '1') return;
  modal.dataset.wired = '1';
  for (const type of ['pointerdown', 'mousedown', 'mouseup', 'click', 'dblclick'] as const) {
    modal.addEventListener(
      type,
      (ev) => {
        ev.stopPropagation();
      },
      false
    );
  }
}
wireRobotModalControls();

document.getElementById('btnWalkClose')?.addEventListener('click', closeWalkModal);
document.getElementById('btnWalkPlay')?.addEventListener('click', () => {
  const ok = sendWalkPath('PLAY');
  setWalkStatus(ok ? '状态：已下发「漫游」→ 人物沿线行走' : '状态：发送失败（请先连接像素流）');
});
document.getElementById('btnWalkPause')?.addEventListener('click', () => {
  const ok = sendWalkPath('PAUSE');
  setWalkStatus(ok ? '状态：已下发「暂停」→ 人物停下' : '状态：发送失败（请先连接像素流）');
});
document.getElementById('btnWalkHome')?.addEventListener('click', () => {
  const ok = sendWalkPath('HOME');
  setWalkStatus(ok ? '状态：已下发「归位」→ 返回起点' : '状态：发送失败（请先连接像素流）');
});
document.getElementById('btnWalkFrustum')?.addEventListener('click', () => {
  walkFrustumOn = !walkFrustumOn;
  syncWalkToggleUi();
  sendWalkPath('FRUSTUM', { showFrustum: walkFrustumOn });
  setWalkStatus(walkFrustumOn ? '状态：视锥体已显示' : '状态：视锥体已隐藏');
});
document.getElementById('btnWalkCam')?.addEventListener('click', () => {
  const next = !walkCamOn;
  walkCamOn = next;
  syncWalkToggleUi();
  const ok = sendWalkPath('DRONE_VIEW', { droneView: next });
  if (!ok) {
    walkCamOn = !next;
    syncWalkToggleUi();
    setWalkStatus('状态：发送失败（请先连接像素流）');
    return;
  }
  if (next) {
    sendWalkPath('VISION_MODE', { visionMode: walkVisionMode, droneView: true });
    setWalkStatus(`状态：已开启跟随视角 · ${droneVisionLabels[walkVisionMode]} · 等待 UE 回执`);
    startWalkPreviewLoop();
  } else {
    setWalkStatus('状态：已下发关闭跟随视角 · 等待 UE 回执');
    document.getElementById('walkPreview')?.classList.remove('has-feed');
    stopWalkPreviewLoop();
  }
});

document.getElementById('walkVisionModes')?.addEventListener('click', (ev) => {
  const btn = (ev.target as HTMLElement | null)?.closest('button[data-vision]') as HTMLButtonElement | null;
  if (!btn) return;
  const mode = String(btn.dataset.vision || '').toUpperCase() as typeof walkVisionMode;
  if (!droneVisionLabels[mode]) return;
  walkVisionMode = mode;
  syncWalkVisionUi();
  if (!walkCamOn) {
    walkCamOn = true;
    syncWalkToggleUi();
    sendWalkPath('DRONE_VIEW', { droneView: true });
  }
  const ok = sendWalkPath('VISION_MODE', { visionMode: walkVisionMode, droneView: true });
  setWalkStatus(
    ok
      ? `状态：视觉模式 → ${droneVisionLabels[walkVisionMode]}（仅小窗）`
      : '状态：发送失败（请先连接像素流）'
  );
});

document.getElementById('walkViewModes')?.addEventListener('click', (ev) => {
  const btn = (ev.target as HTMLElement | null)?.closest('button[data-view]') as HTMLButtonElement | null;
  if (!btn) return;
  const mode = String(btn.dataset.view || '').toUpperCase() as typeof walkPatrolView;
  if (!droneViewLabels[mode]) return;
  walkPatrolView = mode;
  syncWalkViewModeUi();
  const ok = sendWalkPath('VIEW_MODE', { viewMode: mode });
  const viewLabel = mode === 'FPV' ? '人物第一人称' : droneViewLabels[mode];
  setWalkStatus(
    ok ? `状态：主场景视角 → ${viewLabel}` : '状态：发送失败（请先连接像素流）'
  );
});

function wireWalkModalControls() {
  const modal = document.getElementById('walkModal');
  if (!modal || modal.dataset.wired === '1') return;
  modal.dataset.wired = '1';
  for (const type of ['pointerdown', 'mousedown', 'mouseup', 'click', 'dblclick'] as const) {
    modal.addEventListener(
      type,
      (ev) => {
        ev.stopPropagation();
      },
      false
    );
  }
}
wireWalkModalControls();

// UE → Web：机载预览帧 / 开关状态 / PATH_RENDER 回执
type DroneChunkBuf = {
  parts: string[];
  n: number;
  got: number;
  mime: string;
  b64Len: number;
  visionMode: string;
  at: number;
};
const droneChunkBufs = new Map<number, DroneChunkBuf>();

function applyDroneFramePayload(data: Record<string, unknown>, b64: string) {
  const mime = String(data.mime || 'image/jpeg');
  const expect = Number(data.b64Len ?? 0);
  if (expect > 0 && Math.abs(b64.length - expect) > 8) {
    console.warn('[patrol] base64 length mismatch', b64.length, expect, 'jpegBytes=', data.jpegBytes);
    if (document.getElementById('walkModal')?.classList.contains('is-open')) {
      setWalkPreviewHint('跟随帧不完整（通道截断），已丢弃');
    } else if (document.getElementById('robotModal')?.classList.contains('is-open')) {
      setRobotPreviewHint('车载帧不完整（通道截断），已丢弃');
    } else {
      setDronePreviewHint('机载帧不完整（通道截断），已丢弃');
    }
    return;
  }
  const vm = String(data.visionMode || '').toUpperCase() as typeof droneVisionMode;
  const walkOpen = !!document.getElementById('walkModal')?.classList.contains('is-open');
  const robotOpen = !!document.getElementById('robotModal')?.classList.contains('is-open');
  if (walkOpen) {
    if (!walkCamOn) return;
    if (droneVisionLabels[vm] && vm !== walkVisionMode) {
      walkVisionMode = vm;
      syncWalkVisionUi();
    }
    paintWalkPreviewFrame(b64, mime);
    return;
  }
  if (robotOpen) {
    if (!robotCamOn) return;
    if (droneVisionLabels[vm] && vm !== robotVisionMode) {
      robotVisionMode = vm;
      syncRobotVisionUi();
    }
    paintRobotPreviewFrame(b64, mime);
    return;
  }
  if (!droneCamOn) return;
  if (droneVisionLabels[vm] && vm !== droneVisionMode) {
    droneVisionMode = vm;
    syncDroneVisionUi();
  }
  paintDronePreviewFrame(b64, mime);
}

onUeEvent((evt) => {
  const et = String(evt.eventType || '');
  if (et === 'PATH_DRONE_FRAME') {
    if (!droneCamOn && !robotCamOn && !walkCamOn) return;
    const data = (evt.data as Record<string, unknown>) || {};
    const b64 = String(data.image || '');
    const chunked = data.chunked === true || Number(data.chunks || 0) > 0;
    if (chunked) {
      const frameId = Number(data.frameId || 0);
      const n = Math.max(1, Number(data.chunks || 1));
      if (frameId > 0) {
        droneChunkBufs.set(frameId, {
          parts: new Array(n).fill(''),
          n,
          got: 0,
          mime: String(data.mime || 'image/jpeg'),
          b64Len: Number(data.b64Len || 0),
          visionMode: String(data.visionMode || ''),
          at: Date.now()
        });
        // 清理过期缓冲，避免内存涨
        if (droneChunkBufs.size > 8) {
          const now = Date.now();
          for (const [id, buf] of droneChunkBufs) {
            if (now - buf.at > 5000) droneChunkBufs.delete(id);
          }
        }
      }
      return;
    }
    if (!b64) return;
    applyDroneFramePayload(data, b64);
    return;
  }
  if (et === 'PATH_DRONE_CHUNK') {
    if (!droneCamOn && !robotCamOn && !walkCamOn) return;
    const data = (evt.data as Record<string, unknown>) || {};
    const frameId = Number(data.frameId || 0);
    const i = Number(data.i ?? -1);
    const n = Number(data.n || 0);
    const piece = String(data.data || '');
    if (!frameId || i < 0 || !piece) return;
    let buf = droneChunkBufs.get(frameId);
    if (!buf) {
      buf = {
        parts: new Array(Math.max(1, n)).fill(''),
        n: Math.max(1, n),
        got: 0,
        mime: 'image/jpeg',
        b64Len: 0,
        visionMode: '',
        at: Date.now()
      };
      droneChunkBufs.set(frameId, buf);
    }
    if (i >= buf.parts.length) return;
    if (!buf.parts[i]) {
      buf.parts[i] = piece;
      buf.got += 1;
    } else {
      buf.parts[i] = piece;
    }
    buf.at = Date.now();
    if (buf.got < buf.n) return;
    const assembled = buf.parts.join('');
    droneChunkBufs.delete(frameId);
    applyDroneFramePayload(
      { mime: buf.mime, b64Len: buf.b64Len || assembled.length, visionMode: buf.visionMode },
      assembled
    );
    return;
  }
  if (et === 'PLAN_VIEW_FRAME' || et === 'PLAN_VIEW_CHUNK') {
    const handler = (window as Window & { handleWorkPlanUeEvent?: (e: Record<string, unknown>) => void })
      .handleWorkPlanUeEvent;
    if (typeof handler === 'function') {
      handler(evt);
    }
    return;
  }
  if (et === 'PATH_DRONE_VIEW') {
    const data = (evt.data as Record<string, unknown>) || {};
    const on = !!data.droneView;
    const streamingOn = data.previewStreaming === true;
    // 多机体时非推流源也会回 true/false；仅以「正在推流」或「明确关闭」更新 UI
    if (on && !streamingOn) {
      return;
    }
    const walkOpen = !!document.getElementById('walkModal')?.classList.contains('is-open');
    const robotOpen = !!document.getElementById('robotModal')?.classList.contains('is-open');
    const vm = String(data.visionMode || '').toUpperCase() as typeof droneVisionMode;
    if (walkOpen) {
      walkCamOn = on;
      if (droneVisionLabels[vm]) walkVisionMode = vm;
      syncWalkToggleUi();
      setWalkStatus(
        on
          ? `状态：UE 跟随视角 · 开 · ${droneVisionLabels[walkVisionMode]}（视区内画面推流）`
          : '状态：UE 跟随视角 · 关'
      );
      if (!on) {
        document.getElementById('walkPreview')?.classList.remove('has-feed');
        stopWalkPreviewLoop();
      } else {
        startWalkPreviewLoop();
      }
      return;
    }
    if (robotOpen) {
      robotCamOn = on;
      if (droneVisionLabels[vm]) robotVisionMode = vm;
      syncRobotToggleUi();
      setRobotStatus(
        on
          ? `状态：UE 车载视角 · 开 · ${droneVisionLabels[robotVisionMode]}（视区内画面推流）`
          : '状态：UE 车载视角 · 关'
      );
      if (!on) {
        document.getElementById('robotPreview')?.classList.remove('has-feed');
        stopRobotPreviewLoop();
      } else {
        startRobotPreviewLoop();
      }
      return;
    }
    droneCamOn = on;
    if (droneVisionLabels[vm]) {
      droneVisionMode = vm;
    }
    syncDroneToggleUi();
    setDroneStatus(
      on
        ? `状态：UE 机载视角 · 开 · ${droneVisionLabels[droneVisionMode]}（视区内画面推流）`
        : '状态：UE 机载视角 · 关'
    );
    if (!on) {
      document.getElementById('dronePreview')?.classList.remove('has-feed');
      stopDronePreviewLoop();
    } else {
      startDronePreviewLoop();
    }
    return;
  }
  if (et !== 'ACTION_RESULT') return;
  if (String(evt.actionType || '').toUpperCase() !== 'PATH_RENDER') return;
  const data = (evt.data as Record<string, unknown>) || {};
  const op = String(data.operateType || '').toUpperCase();
  const pathType = String(data.pathType || '').toUpperCase();
  const affected = Number(data.affected ?? -1);
  const ok = evt.ok !== false && evt.success !== false;
  const err = String(evt.error || '');
  const rev = String(data.pathCtrlRev || '');
  const patrolUi: 'UAV' | 'ROBOT' | 'WALK' =
    pathType === 'WALK' || pathType === 'PERSON' || pathType === 'HUMAN'
      ? 'WALK'
      : pathType === 'ROBOT'
        ? 'ROBOT'
        : pathType === 'UAV' || pathType === 'DRONE'
          ? 'UAV'
          : document.getElementById('walkModal')?.classList.contains('is-open')
            ? 'WALK'
            : document.getElementById('robotModal')?.classList.contains('is-open')
              ? 'ROBOT'
              : 'UAV';
  const setStatus =
    patrolUi === 'WALK' ? setWalkStatus : patrolUi === 'ROBOT' ? setRobotStatus : setDroneStatus;

  // 旧二进制：收到 PLAY/DRONE_VIEW 却回 Missing pathId，且无 pathCtrlRev
  if (!ok && /Missing pathId/i.test(err)) {
    setStatus(
      '状态：根因=UE 旧 DLL（PATH 不认 operateType）。请关编辑器完整编译后再开；回执应含 pathCtrlRev=PATH_CTRL_20260817c'
    );
    console.warn('[patrol] stale UDTSpatialHandler — Missing pathId', evt);
    return;
  }
  if (ok && rev && !/^PATH_CTRL_20260817[a-z]$/.test(rev)) {
    console.warn('[patrol] unexpected pathCtrlRev', rev);
  }
  if (ok && op && !rev) {
    console.warn('[patrol] PATH_RENDER ok but missing pathCtrlRev — unexpected build', evt);
  }

  if (op === 'DRONE_VIEW') {
    if (ok) {
      const on = data.droneView === true || data.droneView === 1 || data.droneView === 'true';
      if (patrolUi === 'WALK') {
        walkCamOn = on;
        syncWalkToggleUi();
        if (!on) {
          document.getElementById('walkPreview')?.classList.remove('has-feed');
          stopWalkPreviewLoop();
        } else {
          startWalkPreviewLoop();
        }
        setWalkStatus(
          on
            ? `状态：跟随预览已开（命中 ${affected}）· ${droneVisionLabels[walkVisionMode]}`
            : `状态：跟随预览已关（命中 ${affected}）`
        );
      } else if (patrolUi === 'ROBOT') {
        robotCamOn = on;
        syncRobotToggleUi();
        if (!on) {
          document.getElementById('robotPreview')?.classList.remove('has-feed');
          stopRobotPreviewLoop();
        } else {
          startRobotPreviewLoop();
        }
        setRobotStatus(
          on
            ? `状态：车载预览已开（命中 ${affected}）· ${droneVisionLabels[robotVisionMode]}`
            : `状态：车载预览已关（命中 ${affected}）`
        );
      } else {
        droneCamOn = on;
        syncDroneToggleUi();
        if (!on) {
          document.getElementById('dronePreview')?.classList.remove('has-feed');
          stopDronePreviewLoop();
        } else {
          startDronePreviewLoop();
        }
        setDroneStatus(
          on
            ? `状态：机载预览已开（命中 ${affected}）· ${droneVisionLabels[droneVisionMode]}`
            : `状态：机载预览已关（命中 ${affected}）`
        );
      }
    } else {
      setStatus(`状态：视角指令失败 ${err}`);
    }
    return;
  }
  if (op === 'VISION_MODE' || op === 'VISION') {
    const fallbackVm =
      patrolUi === 'WALK' ? walkVisionMode : patrolUi === 'ROBOT' ? robotVisionMode : droneVisionMode;
    const vm = String(data.visionMode || fallbackVm).toUpperCase() as typeof droneVisionMode;
    if (droneVisionLabels[vm]) {
      if (patrolUi === 'WALK') {
        walkVisionMode = vm;
        syncWalkVisionUi();
      } else if (patrolUi === 'ROBOT') {
        robotVisionMode = vm;
        syncRobotVisionUi();
      } else {
        droneVisionMode = vm;
        syncDroneVisionUi();
      }
    }
    const cur =
      patrolUi === 'WALK' ? walkVisionMode : patrolUi === 'ROBOT' ? robotVisionMode : droneVisionMode;
    setStatus(
      ok
        ? `状态：视觉模式 ${droneVisionLabels[cur]}（命中 ${affected}）`
        : `状态：视觉模式失败 ${err}`
    );
    return;
  }
  if (op === 'PLAY' || op === 'RESUME') {
    if (!ok) {
      const miss = Number(data.missingBind ?? 0);
      const seen = Number(data.seenInWorld ?? 0);
      const kind = patrolUi;
      const verb = patrolUi === 'WALK' ? '漫游' : patrolUi === 'ROBOT' ? '行驶' : '飞行';
      const msg =
        seen <= 0
          ? `${verb}失败：场景中无 PathFollower（请确认已编译最新 C++ 并 PIE）`
          : miss > 0
            ? `${verb}失败：有组件但缺样条/机体绑定 ×${miss}`
            : `${verb}失败：${err || '未匹配 ' + kind}`;
      setStatus(`状态：${msg}`);
      console.warn('[patrol]', msg, evt);
    } else {
      setStatus(
        patrolUi === 'WALK'
          ? `状态：漫游中（命中 ${affected}）· ${WALK_PATH_ID}`
          : patrolUi === 'ROBOT'
            ? `状态：行驶中（命中 ${affected}）· ${ROBOT_PATH_ID}`
            : `状态：飞行中（命中 ${affected}）`
      );
    }
    dispatchPatrolSidebarEvent({ op, ok, pathType, affected, data, err });
    return;
  }
  if (op === 'PAUSE') {
    setStatus(ok ? `状态：已暂停（命中 ${affected}）` : `状态：暂停失败 ${err}`);
    dispatchPatrolSidebarEvent({ op, ok, pathType, affected, data, err });
  } else if (op === 'HOME' || op === 'RESET') {
    setStatus(ok ? `状态：已归位（命中 ${affected}）` : `状态：归位失败 ${err}`);
    dispatchPatrolSidebarEvent({ op, ok, pathType, affected, data, err });
  } else if (op === 'VIEW_MODE' || op === 'PATROL_VIEW') {
    const fallbackView =
      patrolUi === 'WALK' ? walkPatrolView : patrolUi === 'ROBOT' ? robotPatrolView : dronePatrolView;
    const vm = String(data.viewMode || fallbackView).toUpperCase() as typeof dronePatrolView;
    if (droneViewLabels[vm]) {
      if (patrolUi === 'WALK') {
        walkPatrolView = vm;
        syncWalkViewModeUi();
      } else if (patrolUi === 'ROBOT') {
        robotPatrolView = vm;
        syncRobotViewModeUi();
      } else {
        dronePatrolView = vm;
        syncDroneViewModeUi();
      }
    }
    const cur =
      patrolUi === 'WALK' ? walkPatrolView : patrolUi === 'ROBOT' ? robotPatrolView : dronePatrolView;
    const viewLabel =
      cur === 'FPV'
        ? patrolUi === 'WALK'
          ? '人物第一人称'
          : patrolUi === 'ROBOT'
            ? '车载第一人称'
            : droneViewLabels[cur]
        : droneViewLabels[cur];
    setStatus(
      ok
        ? `状态：主场景视角 → ${viewLabel}（命中 ${affected}）`
        : `状态：视角切换失败 ${err}`
    );
  } else if (op === 'SHOW_SCENE' || op === 'SHOW') {
    const paths = Number(data.pathCount ?? 0);
    const agents = Number(data.agentCount ?? 0);
    setStatus(
      patrolUi === 'WALK'
        ? `状态：已显示 ${WALK_PATH_ID} 航线 ${paths} / 机体 ${agents} · 待命${rev ? ' · ' + rev : ''}`
        : patrolUi === 'ROBOT'
          ? `状态：已显示 ${ROBOT_PATH_ID} 航线 ${paths} / 机体 ${agents} · 待命${rev ? ' · ' + rev : ''}`
          : `状态：已显示航线 ${paths} / 无人机 ${agents} · 待命${rev ? ' · ' + rev : ''}`
    );
    dispatchPatrolSidebarEvent({ op, ok, pathType, affected, data, err });
  } else if (!ok && !op) {
    setStatus(`状态：UE 拒绝 PATH_RENDER（${err || '未知'}）。请完整编译后再试`);
    console.warn('[patrol] PATH_RENDER fail without operateType — likely stale UE binary', evt);
  }
});

function dispatchPatrolSidebarEvent(payload: Record<string, unknown>) {
  const fn = (window as Window & { handlePatrolUeEvent?: (e: Record<string, unknown>) => void })
    .handlePatrolUeEvent;
  if (typeof fn === 'function') fn(payload);
}
// window.openWeatherModal 在文件末尾与其它 API 一并挂载

(document.getElementById('btnRelease') as HTMLButtonElement).onclick = () =>
  sendAction('RESOURCE_RELEASE', {
    releaseType: el<HTMLSelectElement>('releaseType').value || 'CLEAR_ALL'
  });

function pushDeviceStatus() {
  const deviceId = (document.getElementById('deviceId') as HTMLInputElement | null)?.value.trim() || '';
  const status = (document.getElementById('deviceStatus') as HTMLSelectElement | null)?.value || 'Normal';
  const energized = (document.getElementById('deviceEnergized') as HTMLInputElement | null)?.checked ?? true;
  const loadRaw = (document.getElementById('deviceLoad') as HTMLInputElement | null)?.value.trim() || '';
  const subtitle = (document.getElementById('deviceSubtitle') as HTMLInputElement | null)?.value.trim() || '';
  if (!deviceId) {
    log('DEVICE_STATUS 缺少 deviceId');
    return;
  }
  const item: Record<string, unknown> = { deviceId, status, energized };
  if (loadRaw !== '' && !Number.isNaN(Number(loadRaw))) {
    item.loadPercent = Number(loadRaw);
  }
  if (subtitle) {
    item.subtitle = subtitle;
  } else if (status === 'Alarm') {
    item.subtitle = '告警';
  } else if (status === 'Fault') {
    item.subtitle = '故障';
  }
  sendAction('DEVICE_STATUS', { items: [item] });
  log(
    `DEVICE_STATUS → ${deviceId} ${status}` +
      (item.loadPercent != null ? ` load=${item.loadPercent}` : '') +
      (item.subtitle ? ` sub=${item.subtitle}` : '')
  );
}

(document.getElementById('btnCustom') as HTMLButtonElement).onclick = () => {
  const raw = (document.getElementById('customJson') as HTMLInputElement).value;
  try {
    sendRaw(JSON.parse(raw));
  } catch {
    sendRaw(raw);
  }
};

onUeEvent(() => {
  /* 业务系统可在此挂载弹窗 / 路由 */
});

declare global {
  interface Window {
    pixelStreaming: PixelStreaming | null;
    sendToUE: (d: unknown) => void;
    sendAction: typeof sendAction;
    onUeEvent: typeof onUeEvent;
    openWeatherModal?: () => void;
    closeWeatherModal?: () => void;
    openSettingsModal?: () => void;
    openDroneModal?: () => void;
    openRobotModal?: () => void;
    openWalkModal?: () => void;
    switchPatrolMode?: (mode?: string) => void;
    resetPatrolPanels?: () => void;
    openFloorToolPanel?: () => void;
    closeFloorToolPanel?: () => void;
    toggleFloorToolPanel?: () => void;
    applyBuildingFloorsUi?: (data: Record<string, unknown>) => void;
  }
}
window.sendToUE = sendRaw;
window.sendAction = sendAction;
window.onUeEvent = onUeEvent;
window.sendViewFlyTo = sendViewFlyTo;
window.openWeatherModal = openWeatherModal;
window.closeWeatherModal = closeWeatherModal;
window.openSettingsModal = openSettingsModal;
window.openDroneModal = openDroneModal;
window.openRobotModal = openRobotModal;
window.openWalkModal = openWalkModal;
window.switchPatrolMode = switchPatrolMode;
window.resetPatrolPanels = resetPatrolPanels;

function applyViewerQuery() {
  const params = new URLSearchParams(window.location.search);
  const ws = params.get('ws');
  const streamer = params.get('streamer');
  const embed = params.get('embed') === '1';
  const wsInput = document.getElementById('wsUrl') as HTMLInputElement | null;
  if (ws && wsInput) wsInput.value = ws;
  const sidInput = document.getElementById('streamerId') as HTMLInputElement | null;
  if (streamer && sidInput) sidInput.value = streamer;
  if (embed) document.body.classList.add('ps-embed');
}

applyViewerQuery();
connect();

installBigScreen();
installGisDock({ send: sendActionQuiet });
