/**
 * 大屏面板整合：把 scene2 大屏(yewujiemian/3/scene2.html)的
 * 样式 + 面板 DOM + 逻辑脚本合并进本页(#player 之上)，与主页面共用同一条像素流。
 *
 * - 同一文档：面板按钮直接走 window.sendAction / window.sendToUE（main.ts 已暴露）。
 * - 合并时不加载 scene2 自带的 ps-embed，也不带 fake .yard / ps-player。
 * - 显隐开关在 float-tools「隐屏」；隐藏时仍保留工具条以便再打开。
 */
const SCENE2_URL = `/yewujiemian/3/scene2.html?embed=1&v=${Date.now()}`;

export interface BigScreenHandle {
  root: HTMLElement;
  show(): void;
  hide(): void;
  toggle(): void;
  isVisible(): boolean;
}

let handle: BigScreenHandle | null = null;
let visible = true;

function shouldSkipSrc(src: string): boolean {
  return /ps-embed(\.js)?/i.test(src);
}

function skipInlineScript(text: string): boolean {
  const t = text.trim();
  if (!t) return true;
  if (/ps-embed(\.js)?/.test(t)) return true;
  if (/document\.write/.test(t)) return true;
  return false;
}

function loadStylesheet(href: string): void {
  if (!href || document.querySelector(`link[data-bs-href="${href}"]`)) return;
  const link = document.createElement('link');
  link.rel = 'stylesheet';
  link.href = href;
  link.dataset.bsHref = href;
  document.head.appendChild(link);
}

function loadScript(src: string): Promise<void> {
  if (!src || shouldSkipSrc(src)) return Promise.resolve();
  if (document.querySelector(`script[data-bs-src="${src}"]`)) return Promise.resolve();
  return new Promise((resolve, reject) => {
    const el = document.createElement('script');
    el.src = src;
    el.async = false;
    el.dataset.bsSrc = src;
    el.onload = () => resolve();
    el.onerror = () => reject(new Error(`failed to load ${src}`));
    document.head.appendChild(el);
  });
}

function runInline(text: string): void {
  if (skipInlineScript(text)) return;
  const exec = document.createElement('script');
  exec.textContent = text;
  document.body.appendChild(exec);
}

/** 嵌入宿主页时去掉会盖住像素流的全屏底色 */
const EMBED_OVERRIDE_CSS = `
#bigscreen > #stage {
  background: transparent !important;
}
#bigscreen #stage .yard,
#bigscreen #stage #ps-player,
#bigscreen #stage #psStatus {
  display: none !important;
}
/* 隐藏大屏时保留 float-tools，便于再打开 */
#bigscreen.is-hidden {
  display: block !important;
  pointer-events: none !important;
  background: transparent !important;
}
#bigscreen.is-hidden > #stage > *:not(.float-tools):not(.search-wrap):not(#droneModal):not(#robotModal):not(#walkModal):not(#settingsModal):not(#archiveModal) {
  display: none !important;
}
#bigscreen.is-hidden > #stage .float-tools {
  display: flex !important;
  pointer-events: auto !important;
}
#bigscreen.is-hidden > #stage .search-wrap {
  display: flex !important;
  pointer-events: auto !important;
  z-index: 30 !important;
}
#bigscreen:not(.is-hidden) #stage .search-wrap {
  display: flex !important;
  visibility: visible !important;
  opacity: 1 !important;
  z-index: 30 !important;
}
#bigscreen #stage #droneModal,
#bigscreen #stage #robotModal,
#bigscreen #stage #walkModal,
#bigscreen #stage #settingsModal,
#bigscreen #stage #archiveModal {
  pointer-events: auto !important;
  z-index: 30 !important;
}
/* 兜底：工具条/底栏始终可点 */
#bigscreen .float-tools,
#bigscreen .ftool-menu,
#bigscreen .bottombar,
#bigscreen .decision-devices {
  pointer-events: auto !important;
}
#bigscreen #stage #droneModal.is-open,
#bigscreen #stage #robotModal.is-open,
#bigscreen #stage #walkModal.is-open,
#bigscreen #stage #settingsModal.is-open {
  display: block !important;
}
#bigscreen.is-hidden > #stage #droneModal.is-open,
#bigscreen.is-hidden > #stage #robotModal.is-open,
#bigscreen.is-hidden > #stage #walkModal.is-open {
  display: block !important;
  pointer-events: auto !important;
}
`;

function syncUi(overlay: HTMLElement): void {
  overlay.classList.toggle('is-hidden', !visible);
  const tip = overlay.querySelector('#ftoolBigScreen .tip') as HTMLElement | null;
  if (tip) tip.textContent = visible ? '隐屏' : '显屏';
  const tool = overlay.querySelector('#ftoolBigScreen') as HTMLElement | null;
  if (tool) tool.title = visible ? '隐藏大屏面板' : '显示大屏面板';
}

async function mount(overlay: HTMLElement, html: string): Promise<void> {
  const doc = new DOMParser().parseFromString(html, 'text/html');

  for (const link of Array.from(doc.querySelectorAll('link[rel="stylesheet"]'))) {
    const href = link.getAttribute('href');
    if (href) loadStylesheet(href);
  }

  const css = Array.from(doc.querySelectorAll('style'))
    .map((s) => s.textContent || '')
    .join('\n');
  if (css) {
    const styleEl = document.createElement('style');
    styleEl.dataset.bigscreen = 'scene2';
    styleEl.textContent = css;
    document.head.appendChild(styleEl);
  }
  const override = document.createElement('style');
  override.dataset.bigscreen = 'embed-override';
  override.textContent = EMBED_OVERRIDE_CSS;
  document.head.appendChild(override);

  const clone = doc.body.cloneNode(true) as HTMLBodyElement;
  clone
    .querySelectorAll('script, link, #ps-player, #psStatus, .yard')
    .forEach((el) => el.remove());
  overlay.innerHTML = clone.innerHTML;
  if (!overlay.isConnected) document.body.appendChild(overlay);

  const headAndBodyScripts = Array.from(doc.querySelectorAll('script'));
  const deferredBridge: string[] = [];
  for (const script of headAndBodyScripts) {
    const src = script.getAttribute('src');
    if (!src) continue;
    // 地磁桥依赖 scene2 内联脚本暴露的 MagSceneData，需在内联之后加载
    if (/mag-panel-bridge\.js|mag-gis-agent\.js/i.test(src)) {
      deferredBridge.push(src);
      continue;
    }
    try {
      await loadScript(src);
    } catch (err) {
      console.warn('[bigscreen] 外部脚本加载失败', src, err);
    }
  }
  for (const script of headAndBodyScripts) {
    if (script.getAttribute('src')) continue;
    runInline(script.textContent || '');
  }
  for (const src of deferredBridge) {
    try {
      await loadScript(src.includes('?') ? src : `${src}?t=${Date.now()}`);
    } catch (err) {
      console.warn('[bigscreen] mag-panel-bridge 加载失败', src, err);
    }
  }
  wireBigscreenSettingsButton(overlay);
}

function wireBigscreenSettingsButton(root: HTMLElement): void {
  const btn = root.querySelector('#btnOpenSettings, .icon-btn[title="设置"]') as HTMLElement | null;
  if (!btn || btn.dataset.settingsWired === '1') return;
  btn.dataset.settingsWired = '1';
  btn.addEventListener(
    'click',
    (ev) => {
      ev.preventDefault();
      ev.stopPropagation();
      (window as Window & { openSettingsModal?: () => void }).openSettingsModal?.();
    },
    true
  );
}

export function installBigScreen(): BigScreenHandle | null {
  if (handle) return handle;

  const overlay = document.createElement('div');
  overlay.id = 'bigscreen';
  overlay.className = 'bs-overlay';

  const api: BigScreenHandle = {
    root: overlay,
    show: () => {
      visible = true;
      syncUi(overlay);
    },
    hide: () => {
      visible = false;
      syncUi(overlay);
    },
    toggle: () => {
      visible = !visible;
      syncUi(overlay);
    },
    isVisible: () => visible
  };
  handle = api;

  (window as Window & { toggleBigScreen?: () => void }).toggleBigScreen = () => api.toggle();

  fetch(SCENE2_URL, { cache: 'no-store' })
    .then((res) => {
      if (!res.ok) throw new Error(`HTTP ${res.status}`);
      return res.text();
    })
    .then((html) => mount(overlay, html))
    .then(() => syncUi(overlay))
    .catch((err) => {
      console.warn('[bigscreen] 大屏面板加载失败', err);
      overlay.remove();
      handle = null;
      delete (window as Window & { toggleBigScreen?: () => void }).toggleBigScreen;
    });

  return handle;
}
