/**
 * 5500 上的 GIS 工作区：左右面板。空间对象直接映射进虚幻引擎，不再画网页二维地图。
 * 数据走 /mag-proxy → 8092。定位用 VIEW_CONTROL / FLY_TO，图形用 MEASURE / GIS_SYNC。
 */
export type GisBridge = {
  send: (actionType: string, params?: Record<string, unknown>) => boolean;
};

type Mode = 'layers' | 'replay' | 'monitor' | 'dash';
type Tool = 'pan' | 'edit' | 'point' | 'line' | 'polygon' | 'note';
type Cam = 'first' | 'third' | 'bird' | 'free';

type GisType = { objType: string; label: string; color: string; geom: string };
type Geom = { type: string; coordinates: unknown };
type Spatial = {
  id: number;
  name: string;
  objType: string;
  projectId: number | null;
  code: string;
  description: string;
  geometry: Geom | null;
  altitudeMin: number;
  altitudeMax: number;
  status: string;
  attrs: string;
};
type TrackPoint = { lon: number; lat: number; alt: number | null; mag: number | null };
type Device = {
  deviceId: number;
  deviceSn: string;
  onlineStatus: string;
  lon: number;
  lat: number;
  alt: number | null;
  heading: number | null;
  mag: number | null;
};
type Cell = { lonMin: number; lonMax: number; latMin: number; latMax: number; sigma: number };
type Mission = { id: number; name: string; code: string; status: string; projectId: number | null };
type TreeNode = { id: string; name: string; type: string; children?: TreeNode[] };

const R = 20037508.342789244;
const LON0 = (117.17079 * Math.PI) / 180;
const LAT0 = (31.84059 * Math.PI) / 180;
const H0 = 284;
const A = 6378137;
const E2 = (1 / 298.257223563) * (2 - 1 / 298.257223563);
const CAM_UP: Record<Cam, number> = { first: 200, third: 4000, bird: 40000, free: 12000 };
const CAM_LABEL: Record<Cam, string> = {
  first: '第一人称',
  third: '第三人称',
  bird: '鸟瞰',
  free: '自由'
};

let bridge: GisBridge = { send: () => false };
let mode: Mode = 'dash';
let tool: Tool = 'pan';
let cam: Cam = 'third';
let toolsOpen = false;
let dualOn = false;
let trackOn = true;
let devicesOn = true;
let terrainOn = false;
let buildingsOn = true;
let profileOn = false;
let heightsOn = false;
let dfOn = false;
let colorOn = false;
let prodStatus = '';
let leftOpen = true;
let rightOpen = true;
let streamOk: boolean | null = null;

let types: GisType[] = [];
let features: Spatial[] = [];
let enabled = new Set<string>();
let projectFilter = 'all';
let nameFilter = '';
let selectedId: number | null = null;
let missions: Mission[] = [];
let missionId: number | null = null;
let track: TrackPoint[] = [];
let trackIndex = 0;
let playing = false;
let playTimer = 0;
let speed = 1;
let replayNote = '';
let devices: Device[] = [];
let selectedDevice = 0;
let metrics: Record<string, unknown> | null = null;
let products: Array<{ name: string; version: string; status: string; coverageRatio: string }> = [];
let history: Array<{ version: string; status: string; publishDate: string; sourceTask: string }> = [];
let tree: TreeNode[] = [];
let cells: Cell[] = [];
let cellsNote = '';
let draft: Array<[number, number]> = [];
let statusText = '正在读取 GIS…';

let view = { cx: 0, cy: 0, ppm: 1, fitted: false };
const drag: { kind: string; x: number; y: number; cx: number; cy: number; id?: number; at?: number } = {
  kind: '',
  x: 0,
  y: 0,
  cx: 0,
  cy: 0
};

const ORIGIN = ecef(117.17079, 31.84059, H0);

function ecef(lonDeg: number, latDeg: number, h: number): [number, number, number] {
  const lon = (lonDeg * Math.PI) / 180;
  const lat = (latDeg * Math.PI) / 180;
  const s = Math.sin(lat);
  const n = A / Math.sqrt(1 - E2 * s * s);
  return [
    (n + h) * Math.cos(lat) * Math.cos(lon),
    (n + h) * Math.cos(lat) * Math.sin(lon),
    (n * (1 - E2) + h) * s
  ];
}

function toLocalCm(lon: number, lat: number, h: number): [number, number, number] {
  const [x, y, z] = ecef(lon, lat, h);
  const dx = x - ORIGIN[0];
  const dy = y - ORIGIN[1];
  const dz = z - ORIGIN[2];
  const east = -Math.sin(LON0) * dx + Math.cos(LON0) * dy;
  const north =
    -Math.sin(LAT0) * Math.cos(LON0) * dx -
    Math.sin(LAT0) * Math.sin(LON0) * dy +
    Math.cos(LAT0) * dz;
  const up = Math.cos(LAT0) * Math.cos(LON0) * dx + Math.cos(LAT0) * Math.sin(LON0) * dy + Math.sin(LAT0) * dz;
  return [east * 100, -north * 100, up * 100];
}

function mercX(lon: number): number {
  return (lon / 180) * R;
}
function mercY(lat: number): number {
  const r = Math.max(-85, Math.min(85, lat));
  return (Math.log(Math.tan(Math.PI / 4 + (r * Math.PI) / 360)) / Math.PI) * R;
}
function invMerc(x: number, y: number): [number, number] {
  return [(x / R) * 180, (Math.atan(Math.sinh((y / R) * Math.PI)) * 180) / Math.PI];
}

function num(v: unknown): number | null {
  const n = typeof v === 'number' ? v : typeof v === 'string' && v.trim() !== '' ? Number(v) : NaN;
  return Number.isFinite(n) ? n : null;
}

function esc(s: string): string {
  return s.replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]!));
}

async function apiSend(method: string, path: string, body?: unknown): Promise<unknown> {
  const res = await fetch('/mag-proxy' + path, {
    method,
    headers: body === undefined ? { Accept: 'application/json' } : { Accept: 'application/json', 'Content-Type': 'application/json' },
    body: body === undefined ? undefined : JSON.stringify(body)
  });
  const text = await res.text();
  let payload: { code?: number; msg?: string; data?: unknown } = {};
  try {
    payload = text ? JSON.parse(text) : {};
  } catch {
    throw new Error(text.slice(0, 180) || res.statusText);
  }
  if (!res.ok || (payload.code != null && payload.code !== 200)) {
    throw new Error(payload.msg || res.statusText || '请求失败');
  }
  return payload.data;
}

const apiGet = (path: string) => apiSend('GET', path);

function parseGeom(raw: unknown): Geom | null {
  if (!raw) return null;
  if (typeof raw === 'string') {
    try {
      return parseGeom(JSON.parse(raw));
    } catch {
      return null;
    }
  }
  if (typeof raw === 'object' && raw && 'type' in raw) return raw as Geom;
  return null;
}

function normalizeSpatial(raw: Record<string, unknown>): Spatial {
  return {
    id: Number(raw.id),
    name: String(raw.name || raw.code || raw.id || ''),
    objType: String(raw.objType || 'unknown'),
    projectId: num(raw.projectId),
    code: String(raw.code || ''),
    description: String(raw.description || ''),
    geometry: parseGeom(raw.geometry),
    altitudeMin: num(raw.altitudeMin) ?? 0,
    altitudeMax: num(raw.altitudeMax) ?? 0,
    status: String(raw.status || ''),
    attrs: typeof raw.attrs === 'string' ? raw.attrs : raw.attrs ? JSON.stringify(raw.attrs) : ''
  };
}

function labelOf(objType: string): string {
  return types.find((t) => t.objType === objType)?.label || objType;
}
function colorOf(objType: string): string {
  return types.find((t) => t.objType === objType)?.color || '#7ec8ff';
}
function isBuildingType(objType: string): boolean {
  return /building|白膜|建筑/i.test(objType + labelOf(objType));
}

function eachLine(geom: Geom | null, fn: (line: number[][]) => void) {
  if (!geom) return;
  const c = geom.coordinates as number[][][];
  if (geom.type === 'LineString') fn(geom.coordinates as number[][]);
  else if (geom.type === 'MultiLineString') (geom.coordinates as number[][][]).forEach(fn);
  else if (geom.type === 'Polygon') fn((geom.coordinates as number[][][])[0] || []);
  else if (geom.type === 'MultiPolygon') (c as unknown as number[][][][]).forEach((p) => fn(p[0] || []));
}

function centroid(f: Spatial): [number, number] | null {
  const g = f.geometry;
  if (!g) return null;
  if (g.type === 'Point') {
    const p = g.coordinates as number[];
    return [Number(p[0]), Number(p[1])];
  }
  let n = 0;
  let x = 0;
  let y = 0;
  eachLine(g, (line) => {
    for (const p of line) {
      if (!p || p.length < 2) continue;
      x += Number(p[0]);
      y += Number(p[1]);
      n++;
    }
  });
  return n ? [x / n, y / n] : null;
}

function setStatus(text: string) {
  statusText = text;
  const el = document.getElementById('gisStatus');
  if (el) el.textContent = text;
}

function mapExpanded(): boolean {
  return dualOn || toolsOpen || colorOn;
}

function cssSize(): { w: number; h: number } {
  const canvas = document.getElementById('gisCanvas') as HTMLCanvasElement | null;
  const parent = canvas?.parentElement;
  if (!parent) return { w: 1, h: 1 };
  const r = parent.getBoundingClientRect();
  return { w: Math.max(1, r.width), h: Math.max(1, r.height) };
}

function project(lon: number, lat: number, w: number, h: number): [number, number] {
  return [w / 2 + (mercX(lon) - view.cx) * view.ppm, h / 2 - (mercY(lat) - view.cy) * view.ppm];
}
function unproject(px: number, py: number, w: number, h: number): [number, number] {
  return invMerc(view.cx + (px - w / 2) / view.ppm, view.cy - (py - h / 2) / view.ppm);
}

function visibleFeatures(): Spatial[] {
  return features.filter((f) => {
    if (!enabled.has(f.objType)) return false;
    if (projectFilter !== 'all' && String(f.projectId ?? '') !== projectFilter) return false;
    return !!f.geometry;
  });
}

function collectFitPoints(): Array<[number, number]> {
  const pts: Array<[number, number]> = [];
  if (colorOn && cells.length && mode === 'dash') {
    cells.forEach((c) => pts.push([(c.lonMin + c.lonMax) / 2, (c.latMin + c.latMax) / 2]));
    return pts;
  }
  for (const f of visibleFeatures()) {
    const g = f.geometry;
    if (!g) continue;
    if (g.type === 'Point') {
      const p = g.coordinates as number[];
      pts.push([Number(p[0]), Number(p[1])]);
    } else {
      eachLine(g, (line) => line.forEach((p) => pts.push([Number(p[0]), Number(p[1])])));
    }
  }
  if (trackOn) track.forEach((p) => pts.push([p.lon, p.lat]));
  if (devicesOn) devices.forEach((d) => pts.push([d.lon, d.lat]));
  return pts.filter((p) => Number.isFinite(p[0]) && Number.isFinite(p[1]));
}

function fitTo(pts: Array<[number, number]>) {
  const { w, h } = cssSize();
  if (pts.length === 0 || w < 2 || h < 2) return;
  let minX = Infinity;
  let minY = Infinity;
  let maxX = -Infinity;
  let maxY = -Infinity;
  for (const [lon, lat] of pts) {
    const x = mercX(lon);
    const y = mercY(lat);
    minX = Math.min(minX, x);
    maxX = Math.max(maxX, x);
    minY = Math.min(minY, y);
    maxY = Math.max(maxY, y);
  }
  const dx = Math.max(maxX - minX, 50);
  const dy = Math.max(maxY - minY, 50);
  view.cx = (minX + maxX) / 2;
  view.cy = (minY + maxY) / 2;
  view.ppm = Math.min((w * 0.86) / dx, (h * 0.86) / dy);
  view.fitted = true;
}

function resizeCanvas() {
  const canvas = document.getElementById('gisCanvas') as HTMLCanvasElement | null;
  if (!canvas) return;
  const { w, h } = cssSize();
  const dpr = Math.min(2, window.devicePixelRatio || 1);
  canvas.width = Math.floor(w * dpr);
  canvas.height = Math.floor(h * dpr);
  canvas.style.width = w + 'px';
  canvas.style.height = h + 'px';
  if (!view.fitted) fitTo(collectFitPoints());
  draw();
}

function draw() {
  const canvas = document.getElementById('gisCanvas') as HTMLCanvasElement | null;
  if (!canvas) return;
  const ctx = canvas.getContext('2d');
  if (!ctx) return;
  const { w, h } = cssSize();
  const dpr = canvas.width / w;
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  ctx.clearRect(0, 0, w, h);
  ctx.fillStyle = '#071422';
  ctx.fillRect(0, 0, w, h);
  if (terrainOn) drawGraticule(ctx, w, h);
  if (colorOn) drawCells(ctx, w, h);
  for (const f of visibleFeatures()) drawFeature(ctx, f, w, h, f.id === selectedId);
  if (trackOn) drawTrack(ctx, w, h);
  if (devicesOn) drawDevices(ctx, w, h);
  drawDraft(ctx, w, h);
  drawCharts();
}

function drawGraticule(ctx: CanvasRenderingContext2D, w: number, h: number) {
  ctx.save();
  ctx.strokeStyle = 'rgba(126,200,255,0.18)';
  ctx.lineWidth = 1;
  const [lon0, lat0] = unproject(0, 0, w, h);
  const [lon1, lat1] = unproject(w, h, w, h);
  const step = 0.01;
  ctx.beginPath();
  for (let lon = Math.floor(Math.min(lon0, lon1) / step) * step; lon <= Math.max(lon0, lon1); lon += step) {
    const a = project(lon, Math.min(lat0, lat1), w, h);
    const b = project(lon, Math.max(lat0, lat1), w, h);
    ctx.moveTo(a[0], a[1]);
    ctx.lineTo(b[0], b[1]);
  }
  for (let lat = Math.floor(Math.min(lat0, lat1) / step) * step; lat <= Math.max(lat0, lat1); lat += step) {
    const a = project(Math.min(lon0, lon1), lat, w, h);
    const b = project(Math.max(lon0, lon1), lat, w, h);
    ctx.moveTo(a[0], a[1]);
    ctx.lineTo(b[0], b[1]);
  }
  ctx.stroke();
  ctx.restore();
}

function sigmaColor(v: number): string {
  const t = Math.max(0, Math.min(1, v / 30));
  const r = Math.round(40 + 215 * t);
  const g = Math.round(210 - 120 * t);
  const b = Math.round(230 - 180 * t);
  return `rgba(${r},${g},${b},0.72)`;
}

function drawCells(ctx: CanvasRenderingContext2D, w: number, h: number) {
  for (const c of cells) {
    const a = project(c.lonMin, c.latMax, w, h);
    const b = project(c.lonMax, c.latMin, w, h);
    ctx.fillStyle = sigmaColor(c.sigma);
    ctx.fillRect(a[0], a[1], b[0] - a[0], b[1] - a[1]);
  }
}

function traceLine(ctx: CanvasRenderingContext2D, line: number[][], w: number, h: number) {
  let started = false;
  for (const p of line) {
    if (!p || p.length < 2 || !Number.isFinite(p[0]) || !Number.isFinite(p[1])) continue;
    const [x, y] = project(Number(p[0]), Number(p[1]), w, h);
    if (!started) {
      ctx.moveTo(x, y);
      started = true;
    } else ctx.lineTo(x, y);
  }
  return started;
}

function drawFeature(ctx: CanvasRenderingContext2D, f: Spatial, w: number, h: number, active: boolean) {
  const g = f.geometry;
  if (!g) return;
  const color = colorOf(f.objType);
  ctx.save();
  ctx.lineWidth = active ? 2.5 : 1.4;
  ctx.strokeStyle = active ? '#ffffff' : color;
  ctx.fillStyle = color;
  if (g.type === 'Point') {
    const p = g.coordinates as number[];
    const [x, y] = project(Number(p[0]), Number(p[1]), w, h);
    ctx.beginPath();
    ctx.arc(x, y, active ? 6 : 4, 0, Math.PI * 2);
    ctx.fill();
    if (heightsOn) labelAt(ctx, x, y, `${f.altitudeMax.toFixed(0)}m`);
  } else if (g.type === 'Polygon' || g.type === 'MultiPolygon') {
    ctx.globalAlpha = 0.82;
    ctx.beginPath();
    eachLine(g, (line) => traceLine(ctx, line, w, h));
    ctx.closePath();
    ctx.globalAlpha = 0.28;
    ctx.fill();
    ctx.globalAlpha = 1;
    ctx.stroke();
    if (heightsOn) {
      const c = centroid(f);
      if (c) {
        const [x, y] = project(c[0], c[1], w, h);
        labelAt(ctx, x, y, `${f.altitudeMin.toFixed(0)}–${f.altitudeMax.toFixed(0)}m`);
      }
    }
  } else {
    ctx.beginPath();
    eachLine(g, (line) => traceLine(ctx, line, w, h));
    ctx.stroke();
  }
  ctx.restore();
}

function labelAt(ctx: CanvasRenderingContext2D, x: number, y: number, text: string) {
  ctx.font = '11px sans-serif';
  ctx.fillStyle = '#d7e6ff';
  ctx.fillText(text, x + 6, y - 6);
}

function drawTrack(ctx: CanvasRenderingContext2D, w: number, h: number) {
  if (track.length < 1) return;
  ctx.save();
  ctx.strokeStyle = '#2dd4a8';
  ctx.lineWidth = 2;
  ctx.beginPath();
  track.forEach((p, i) => {
    const [x, y] = project(p.lon, p.lat, w, h);
    if (i === 0) ctx.moveTo(x, y);
    else ctx.lineTo(x, y);
  });
  ctx.stroke();
  const cur = track[Math.max(0, Math.min(track.length - 1, trackIndex))];
  if (cur) {
    const [x, y] = project(cur.lon, cur.lat, w, h);
    ctx.fillStyle = '#ffe08a';
    ctx.beginPath();
    ctx.arc(x, y, 5, 0, Math.PI * 2);
    ctx.fill();
  }
  ctx.restore();
}

function drawDevices(ctx: CanvasRenderingContext2D, w: number, h: number) {
  for (const d of devices) {
    const [x, y] = project(d.lon, d.lat, w, h);
    ctx.fillStyle = d.onlineStatus === 'ONLINE' ? '#2dd4a8' : '#8b9bb0';
    ctx.beginPath();
    ctx.arc(x, y, d.deviceId === selectedDevice ? 6 : 4, 0, Math.PI * 2);
    ctx.fill();
    labelAt(ctx, x, y, d.deviceSn);
  }
}

function drawDraft(ctx: CanvasRenderingContext2D, w: number, h: number) {
  if (!draft.length) return;
  ctx.save();
  ctx.strokeStyle = '#3d8bfd';
  ctx.fillStyle = '#3d8bfd';
  ctx.lineWidth = 1.5;
  ctx.beginPath();
  draft.forEach((p, i) => {
    const [x, y] = project(p[0], p[1], w, h);
    if (i === 0) ctx.moveTo(x, y);
    else ctx.lineTo(x, y);
    ctx.fillRect(x - 2, y - 2, 4, 4);
  });
  ctx.stroke();
  ctx.restore();
}

function drawCharts() {
  drawSeries(document.getElementById('gisAltChart') as HTMLCanvasElement | null, track.map((p) => p.alt), '#7ec8ff', '高度 m');
  const mags = track.map((_, i) => magAt(i));
  const hasMag = mags.some((v) => v != null);
  drawSeries(
    document.getElementById('gisDfChart') as HTMLCanvasElement | null,
    mags,
    '#f0c14a',
    hasMag ? '磁场模值' : '没有磁测'
  );
  const sel = features.find((f) => f.id === selectedId);
  if (profileOn && sel && mode !== 'replay') {
    drawSeries(
      document.getElementById('gisAltChart') as HTMLCanvasElement | null,
      [sel.altitudeMin, sel.altitudeMax],
      '#7ec8ff',
      '高度区间 m'
    );
  }
}

function magAt(i: number): number | null {
  return track[i]?.mag ?? null;
}

function drawSeries(canvas: HTMLCanvasElement | null, values: Array<number | null>, color: string, caption: string) {
  if (!canvas) return;
  const parent = canvas.parentElement;
  const w = Math.max(80, parent ? parent.clientWidth - 16 : 260);
  const h = 96;
  const dpr = Math.min(2, window.devicePixelRatio || 1);
  canvas.width = Math.floor(w * dpr);
  canvas.height = Math.floor(h * dpr);
  canvas.style.width = w + 'px';
  canvas.style.height = h + 'px';
  const ctx = canvas.getContext('2d');
  if (!ctx) return;
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  ctx.clearRect(0, 0, w, h);
  ctx.fillStyle = '#0d1218';
  ctx.fillRect(0, 0, w, h);
  ctx.fillStyle = '#8b9bb0';
  ctx.font = '11px sans-serif';
  ctx.fillText(caption, 8, 14);
  const nums = values.filter((v): v is number => v != null && Number.isFinite(v));
  if (nums.length < 2) {
    ctx.fillText('没有可画的序列', 8, 40);
    return;
  }
  let min = Math.min(...nums);
  let max = Math.max(...nums);
  if (min === max) {
    min -= 1;
    max += 1;
  }
  ctx.strokeStyle = color;
  ctx.lineWidth = 1.5;
  ctx.beginPath();
  const left = 8;
  const right = w - 8;
  const top = 22;
  const bottom = h - 8;
  values.forEach((v, i) => {
    if (v == null) return;
    const x = left + ((right - left) * i) / Math.max(values.length - 1, 1);
    const y = bottom - ((v - min) / (max - min)) * (bottom - top);
    if (i === 0 || values[i - 1] == null) ctx.moveTo(x, y);
    else ctx.lineTo(x, y);
  });
  ctx.stroke();
  const idx = Math.max(0, Math.min(values.length - 1, trackIndex));
  const cur = values[idx];
  if (cur != null) {
    const x = left + ((right - left) * idx) / Math.max(values.length - 1, 1);
    ctx.fillStyle = '#ffe08a';
    ctx.fillRect(x - 1, top, 2, bottom - top);
  }
}

function placeMap() {
  const floatEl = document.getElementById('gisMapFloat');
  if (!floatEl) return;
  const expanded = mapExpanded();
  floatEl.classList.toggle('is-float', expanded);
  if (!expanded) {
    floatEl.style.display = 'none';
    return;
  }
  floatEl.style.display = '';
  const leftRect = document.getElementById('gisLeft')?.getBoundingClientRect();
  const rightRect = document.getElementById('gisRight')?.getBoundingClientRect();
  const left = leftOpen && leftRect ? Math.round(leftRect.right + 8) : 16;
  let right = rightOpen && rightRect ? Math.round(window.innerWidth - rightRect.left + 8) : 16;
  if (dualOn) right = Math.max(right, Math.round(window.innerWidth / 2));
  floatEl.style.left = left + 'px';
  floatEl.style.right = right + 'px';
  floatEl.style.width = '';
  floatEl.style.top = '';
  floatEl.style.height = '';
  const tag = document.getElementById('gisMapTag');
  if (tag) {
    const bits = ['二维地图'];
    if (dualOn) bits.push('左半二维 / 右半像素流');
    if (terrainOn) bits.push('经纬格网');
    if (colorOn) bits.push(cells.length ? `σ ${cells.length} 格` : '色面');
    tag.textContent = bits.join(' · ');
  }
  requestAnimationFrame(resizeCanvas);
}

function syncToggles() {
  document.querySelectorAll('#gisTabs button[data-mode]').forEach((btn) => {
    btn.classList.toggle('is-on', (btn as HTMLElement).dataset.mode === mode);
  });
  const flag: Record<string, boolean> = {
    dual: dualOn,
    tools: toolsOpen,
    buildings: buildingsOn,
    profile: profileOn,
    color: colorOn
  };
  document.querySelectorAll('#gisPills button[data-act]').forEach((btn) => {
    const act = (btn as HTMLElement).dataset.act || '';
    if (act in flag) btn.classList.toggle('is-off', !flag[act]);
  });
}

function cameraHtml(): string {
  const btns = (Object.keys(CAM_LABEL) as Cam[])
    .map((k) => `<button type="button" data-cam="${k}" class="${k === cam ? 'is-on' : ''}">${CAM_LABEL[k]}</button>`)
    .join('');
  return `<div class="gis-block"><div class="gis-label">视角 · 飞向当前目标</div><div class="gis-row">${btns}</div></div>`;
}

function toolsHtml(): string {
  if (!toolsOpen) return '';
  const item = (id: Tool, text: string) =>
    `<button type="button" data-tool="${id}" class="${tool === id ? 'is-on' : ''}">${text}</button>`;
  return `<div class="gis-block"><div class="gis-label">绘制（写入 8092）</div><div class="gis-row">
    ${item('pan', '平移')}${item('edit', '改节点')}${item('point', '绘点')}${item('line', '绘线')}${item('polygon', '绘面')}${item('note', '标注')}
    <button type="button" data-act="finish">完成</button>
    <button type="button" data-act="delete">删除</button>
  </div></div>`;
}

function formHtml(): string {
  const f = features.find((x) => x.id === selectedId);
  const options = types
    .map((t) => `<option value="${esc(t.objType)}" ${f && f.objType === t.objType ? 'selected' : ''}>${esc(t.label)}</option>`)
    .join('');
  return `<div class="gis-block"><div class="gis-label">属性</div>
    <label>名称</label><input id="gisName" value="${esc(f?.name || '')}" />
    <label>类型</label><select id="gisType">${options}</select>
    <div class="gis-row2"><label>高度下限 m<input id="gisAltMin" type="number" value="${f ? f.altitudeMin : 0}" /></label>
    <label>高度上限 m<input id="gisAltMax" type="number" value="${f ? f.altitudeMax : 50}" /></label></div>
    <button type="button" data-act="save">保存属性</button>
    <p class="gis-hint">${f ? esc(f.code || f.description || f.objType) : '在图上点选对象'}</p>
  </div>`;
}

function layerCounts(): Array<[string, number]> {
  const counts = new Map<string, number>();
  for (const f of features) {
    if (projectFilter !== 'all' && String(f.projectId ?? '') !== projectFilter) continue;
    counts.set(f.objType, (counts.get(f.objType) || 0) + 1);
  }
  return Array.from(counts.entries()).sort((a, b) => b[1] - a[1]);
}

function paintLeft() {
  const body = document.getElementById('gisLeftBody');
  const title = document.getElementById('gisLeftTitle');
  if (!body || !title) return;
  const titles: Record<Mode, string> = {
    layers: '图层目录',
    replay: '航迹回放',
    monitor: '终端监控',
    dash: '磁图产品台账'
  };
  title.textContent = titles[mode];
  const q = nameFilter.trim();
  let html = '';
  if (mode === 'dash') {
    const rows = products.filter((p) => {
      if (prodStatus && p.status !== prodStatus) return false;
      if (q && !`${p.name} ${p.version} ${p.status}`.includes(q)) return false;
      return true;
    });
    const table = rows
      .map(
        (p, i) =>
          `<tr><td>${i + 1}</td><td title="${esc(p.name)}">${esc(p.name || '-')}</td><td>${esc(p.version || '-')}</td><td>${esc(
            p.status || '-'
          )} · ${esc(p.coverageRatio || '-')}</td></tr>`
      )
      .join('');
    const online = devices.filter((d) => d.onlineStatus === 'ONLINE').length;
    const dbRows = metrics ? String(metrics.dbRows ?? '-') : '-';
    const hist = history
      .map((h) => `<p class="gis-hint">${esc(h.version)} · ${esc(h.status)} · ${esc(h.publishDate)} · ${esc(h.sourceTask)}</p>`)
      .join('');
    const nodes = tree
      .map((n) => `<p class="gis-hint">${esc(n.name)}${(n.children || []).map((c) => ` / ${esc(c.name)}`).join('')}</p>`)
      .join('');
    html = `<div class="gis-search">
        <input id="gisFilter" placeholder="产品名称" value="${esc(nameFilter)}" />
        <select id="gisProdStatus">
          <option value="" ${prodStatus === '' ? 'selected' : ''}>全部状态</option>
          <option value="PUBLISHED" ${prodStatus === 'PUBLISHED' ? 'selected' : ''}>已发布</option>
          <option value="GRAY" ${prodStatus === 'GRAY' ? 'selected' : ''}>灰度</option>
          <option value="DRAFT" ${prodStatus === 'DRAFT' ? 'selected' : ''}>草稿</option>
        </select>
      </div>
      <div class="gis-table-wrap"><table class="gis-table"><thead><tr><th>序号</th><th>产品名称</th><th>版本</th><th>状态/覆盖</th></tr></thead>
        <tbody>${table || '<tr><td colspan="4">没有磁图产品</td></tr>'}</tbody></table></div>
      <div class="gis-pager"><span>共 ${rows.length} 条</span></div>
      <div class="gis-head sub"><span class="car">»</span><b>运行统计</b></div>
      <div class="gis-acards">
        <div class="gis-acard"><span>入库行</span><b>${esc(dbRows)}</b></div>
        <div class="gis-acard warn"><span>在线设备</span><b>${online}</b></div>
        <div class="gis-acard hot"><span>磁图产品</span><b>${products.length}</b></div>
      </div>
      <div class="gis-label">版本记录</div>${hist || '<p class="gis-hint">没有版本记录</p>'}
      <div class="gis-label">区域</div>${nodes || '<p class="gis-hint">没有区域树</p>'}
      <p class="gis-hint">${esc(cellsNote || '色面用覆盖格的 σ。这批格子若不在大蜀山，打开色面后点「定位色面」。')}</p>
      <div class="gis-row">
        <button type="button" data-act="fit-sigma">定位色面</button>
        <button type="button" data-act="fit-scene">定位图层</button>
      </div>`;
  } else if (mode === 'layers') {
    const projects = Array.from(new Set(features.map((f) => f.projectId).filter((id): id is number => id != null)));
    const rows = layerCounts().filter(([t]) => !q || labelOf(t).includes(q) || t.includes(q));
    const table = rows
      .map(
        ([t, n], i) => `<tr data-type="${esc(t)}" class="${enabled.has(t) ? 'is-on' : ''}">
          <td>${i + 1}</td>
          <td><i class="swatch" style="background:${esc(colorOf(t))}"></i>${esc(labelOf(t))}</td>
          <td>${n}</td>
          <td>${enabled.has(t) ? '显示' : '关闭'}</td></tr>`
      )
      .join('');
    html = `<div class="gis-search">
        <select id="gisProject"><option value="all">全部项目</option>${projects
          .map((id) => `<option value="${id}" ${projectFilter === String(id) ? 'selected' : ''}>项目 ${id}</option>`)
          .join('')}</select>
        <input id="gisFilter" placeholder="筛选图层" value="${esc(nameFilter)}" />
      </div>
      <div class="gis-table-wrap"><table class="gis-table"><thead><tr><th>序号</th><th>图层</th><th>数量</th><th>状态</th></tr></thead>
        <tbody>${table || '<tr><td colspan="4">没有图层</td></tr>'}</tbody></table></div>
      <div class="gis-pager"><span>共 ${rows.length} 类 · 对象 ${features.length}</span></div>
      ${formHtml()}`;
  } else if (mode === 'replay') {
    const opts = missions
      .map((m) => `<option value="${m.id}" ${m.id === missionId ? 'selected' : ''}>${esc(m.code)} · ${esc(m.name)}</option>`)
      .join('');
    html = `${cameraHtml()}
      <div class="gis-search"><select id="gisMission">${opts}</select></div>
      <div class="gis-row">
        <button type="button" data-act="play">${playing ? '暂停' : '播放'}</button>
        <button type="button" data-act="prev">上一帧</button>
        <button type="button" data-act="next">下一帧</button>
        <select id="gisSpeed">${[0.5, 1, 2, 4, 8]
          .map((s) => `<option value="${s}" ${s === speed ? 'selected' : ''}>${s}x</option>`)
          .join('')}</select>
      </div>
      <input id="gisScrub" type="range" min="0" max="${Math.max(0, track.length - 1)}" value="${trackIndex}" ${
        track.length < 2 ? 'disabled' : ''
      } />
      <p class="gis-hint">${esc(replayNote || '选择任务后加载航迹')}</p>
      <p class="gis-hint">航迹点 ${track.length} · 当前 ${track.length ? trackIndex + 1 : 0}/${track.length}</p>
      <canvas id="gisAltChart"></canvas>
      <canvas id="gisDfChart"></canvas>`;
  } else {
    const d = devices.find((x) => x.deviceId === selectedDevice);
    const table = devices
      .map(
        (item, i) => `<tr data-device="${item.deviceId}" class="${item.deviceId === selectedDevice ? 'is-on' : ''}">
          <td>${i + 1}</td><td>${esc(item.deviceSn)}</td><td>${esc(item.onlineStatus)}</td>
          <td>${item.mag != null ? item.mag.toFixed(0) : '-'}</td></tr>`
      )
      .join('');
    const metricLine = metrics ? `入库 ${metrics.dbRows ?? '-'} 行 · 接收 ${metrics.ingestReceived ?? 0}` : '没有监控摘要';
    html = `${cameraHtml()}
      <div class="gis-table-wrap"><table class="gis-table"><thead><tr><th>序号</th><th>设备</th><th>状态</th><th>|B|</th></tr></thead>
        <tbody>${table || '<tr><td colspan="4">没有设备点</td></tr>'}</tbody></table></div>
      <p class="gis-hint">${d ? `${esc(d.deviceSn)} · ${esc(d.onlineStatus)} · ${d.lon.toFixed(5)}, ${d.lat.toFixed(5)} · 高 ${d.alt ?? '-'} m` : '未选择设备'}</p>
      <p class="gis-hint">${d && d.mag != null ? `磁场模值 ${d.mag.toFixed(1)} nT` : '这台设备没有磁场分量'}</p>
      <p class="gis-hint">${esc(metricLine)}</p>`;
  }
  if (toolsOpen) html += toolsHtml() + (mode === 'layers' ? '' : formHtml());
  if (profileOn && mode !== 'replay') html += '<canvas id="gisAltChart"></canvas>';
  if (dfOn && mode !== 'replay') html += '<canvas id="gisDfChart"></canvas>';
  body.innerHTML = html;
}

function toggleOverlay(flag: string) {
  if (flag === 'track') trackOn = !trackOn;
  else if (flag === 'device') devicesOn = !devicesOn;
  else if (flag === 'grid') {
    terrainOn = !terrainOn;
    setStatus(terrainOn ? '已打开经纬格网。二维视图没有地形高程，高度仍用对象保存的上下限。' : '已关闭经纬格网');
  } else if (flag === 'height') heightsOn = !heightsOn;
  else if (flag === 'df') {
    dfOn = !dfOn;
    setStatus(dfOn ? '磁场曲线使用航迹磁测。没有 ΔF 字段时显示磁场模值。' : '已关闭磁场曲线');
  } else if (flag === 'sigma') {
    colorOn = !colorOn;
    if (colorOn) {
      setStatus('正在加载色面…');
      paint();
      loadCoverage()
        .then(() => {
          setStatus(cellsNote);
          paint();
        })
        .catch((err) => setStatus(err instanceof Error ? err.message : '色面加载失败'));
      return;
    }
    setStatus('已关闭色面');
  }
  paint();
}

function paintRight() {
  const body = document.getElementById('gisRightBody');
  if (!body) return;
  const chk = (on: boolean) => `<span class="chk${on ? ' on' : ''}">${on ? '✓' : ''}</span>`;
  const fixed: Array<[string, string, boolean]> = [
    ['track', '航迹回放', trackOn],
    ['device', '终端设备', devicesOn],
    ['sigma', '色面 σ', colorOn],
    ['grid', '经纬格网', terrainOn],
    ['height', '高度标注', heightsOn],
    ['df', '磁场曲线', dfOn]
  ];
  const overlays = fixed
    .map(
      ([flag, label, on]) =>
        `<div class="gis-layer" data-flag="${flag}"><div class="l">${chk(on)}${label}</div></div>`
    )
    .join('');
  const typesHtml = layerCounts()
    .map(
      ([t, n]) =>
        `<div class="gis-layer" data-type="${esc(t)}"><div class="l">${chk(enabled.has(t))}<i class="swatch" style="background:${esc(
          colorOf(t)
        )}"></i>${esc(labelOf(t))}</div><em>${n}</em></div>`
    )
    .join('');
  body.innerHTML = overlays + typesHtml;
}

function localRing(coords: number[][], alt: number): number[][] {
  const src = coords.filter((p) => p && Number.isFinite(Number(p[0])) && Number.isFinite(Number(p[1])));
  if (!src.length) return [];
  const step = Math.max(1, Math.ceil(src.length / 64));
  const out: number[][] = [];
  for (let i = 0; i < src.length; i += step) {
    const [x, y, z] = toLocalCm(Number(src[i][0]), Number(src[i][1]), alt);
    out.push([Math.round(x), Math.round(y), Math.round(z)]);
  }
  return out;
}

type OverlayShape = { id: string; kind: 'point' | 'line' | 'polygon'; color: string; points: number[][] };

function collectOverlay(): OverlayShape[] {
  const shapes: OverlayShape[] = [];
  for (const f of visibleFeatures()) {
    const g = f.geometry;
    if (!g) continue;
    const alt = f.altitudeMax || f.altitudeMin || 40;
    const color = colorOf(f.objType);
    if (g.type === 'Point') {
      const p = g.coordinates as number[];
      const ring = localRing([[Number(p[0]), Number(p[1])]], alt);
      if (ring.length) shapes.push({ id: String(f.id), kind: 'point', color, points: ring });
    } else if (g.type === 'LineString' || g.type === 'MultiLineString') {
      const lines = g.type === 'LineString' ? [g.coordinates as number[][]] : (g.coordinates as number[][][]);
      lines.forEach((line, i) => {
        const ring = localRing(line, alt);
        if (ring.length >= 2) shapes.push({ id: `${f.id}-${i}`, kind: 'line', color, points: ring });
      });
    } else {
      const rings: number[][][] = [];
      eachLine(g, (line) => rings.push(line));
      rings.forEach((line, i) => {
        const ring = localRing(line, alt);
        if (ring.length >= 3) shapes.push({ id: `${f.id}-r${i}`, kind: 'polygon', color, points: ring });
      });
    }
  }
  if (trackOn && track.length >= 2) {
    const ring = localRing(
      track.map((p) => [p.lon, p.lat]),
      track[trackIndex]?.alt || track[0].alt || 80
    );
    if (ring.length >= 2) shapes.push({ id: 'track', kind: 'line', color: '#2dd4a8', points: ring });
  }
  if (devicesOn) {
    for (const d of devices) {
      const ring = localRing([[d.lon, d.lat]], d.alt || 80);
      if (ring.length) shapes.push({ id: `dev-${d.deviceId}`, kind: 'point', color: d.onlineStatus === 'ONLINE' ? '#2dd4a8' : '#8b9bb0', points: ring });
    }
  }
  if (colorOn) {
    for (const c of cells) {
      const ring = localRing(
        [
          [c.lonMin, c.latMin],
          [c.lonMax, c.latMin],
          [c.lonMax, c.latMax],
          [c.lonMin, c.latMax]
        ],
        80
      );
      if (ring.length >= 3) shapes.push({ id: `cell-${c.lonMin}-${c.latMin}`, kind: 'polygon', color: '#f0c14a', points: ring });
    }
  }
  return shapes;
}

let overlaySig = '';
let pushTimer = 0;

function dockVisible(): boolean {
  const el = document.getElementById('gisDock');
  return !!el && !el.classList.contains('is-off');
}

function pushOverlay(clearOnly = false) {
  const shapes = clearOnly || !dockVisible() ? [] : collectOverlay();
  const sig = clearOnly ? 'clear' : `${shapes.length}:${shapes.map((s) => s.id).join(',')}`;
  if (!clearOnly && sig === overlaySig) return;
  overlaySig = sig;
  const chunk = 24;
  const batches = shapes.length ? Math.ceil(shapes.length / chunk) : 1;
  let accepted = true;
  for (let i = 0; i < batches; i++) {
    const ok = bridge.send('MEASURE', {
      measureType: 'GIS_SYNC',
      clear: i === 0,
      features: shapes.slice(i * chunk, (i + 1) * chunk).map((s) => ({ kind: s.kind, color: s.color, points: s.points }))
    });
    if (!ok) accepted = false;
  }
  if (!accepted) {
    overlaySig = '';
    setStatus('像素流未连接，场景数据还没有写入虚幻引擎');
    return;
  }
  setStatus(
    shapes.length
      ? `已把 ${shapes.length} 个对象映射到虚幻引擎`
      : '已清除虚幻引擎里的 GIS 叠加'
  );
}

function schedulePush() {
  if (!dockVisible()) return;
  window.clearTimeout(pushTimer);
  pushTimer = window.setTimeout(() => pushOverlay(false), 250);
}

function paint() {
  syncToggles();
  paintLeft();
  paintRight();
  setStatus(statusText);
  drawCharts();
  schedulePush();
}

function selectedTarget(): { lon: number; lat: number; alt: number; name: string } | null {
  const f = features.find((x) => x.id === selectedId);
  if (f) {
    const c = centroid(f);
    if (c) return { lon: c[0], lat: c[1], alt: f.altitudeMax || f.altitudeMin || 40, name: f.name };
  }
  if (mode === 'monitor') {
    const d = devices.find((x) => x.deviceId === selectedDevice) || devices[0];
    if (d) return { lon: d.lon, lat: d.lat, alt: d.alt || 80, name: d.deviceSn };
  }
  const p = track[trackIndex];
  if (p) return { lon: p.lon, lat: p.lat, alt: p.alt || 80, name: '航迹' };
  return null;
}

function flyTo(lon: number, lat: number, alt: number, quiet = false) {
  if (quiet && streamOk === false) return;
  const [x, y, z] = toLocalCm(lon, lat, alt);
  const ok = bridge.send('VIEW_CONTROL', {
    viewType: 'FLY_TO',
    x: Math.round(x),
    y: Math.round(y),
    z: Math.round(z + CAM_UP[cam])
  });
  streamOk = ok;
  if (!quiet || ok) {
    setStatus(ok ? `已飞向 ${lon.toFixed(5)}, ${lat.toFixed(5)} · ${CAM_LABEL[cam]}` : '像素流未连接，二维视图已更新');
  }
}

function flySelected() {
  const t = selectedTarget();
  if (!t) {
    setStatus('没有可定位的对象');
    return;
  }
  flyTo(t.lon, t.lat, t.alt);
}

function stopPlay() {
  playing = false;
  if (playTimer) window.clearInterval(playTimer);
  playTimer = 0;
}

function startPlay() {
  if (track.length < 2) {
    setStatus(replayNote || '当前任务没有航迹');
    return;
  }
  playing = true;
  if (playTimer) window.clearInterval(playTimer);
  playTimer = window.setInterval(() => {
    trackIndex = Math.min(track.length - 1, trackIndex + 1);
    if (trackIndex >= track.length - 1) stopPlay();
    const scrub = document.getElementById('gisScrub') as HTMLInputElement | null;
    if (scrub) scrub.value = String(trackIndex);
    const hint = scrub?.parentElement?.querySelector('.gis-hint');
    if (hint) hint.textContent = `${trackIndex + 1}/${track.length}`;
    draw();
    if (trackIndex % Math.max(1, Math.round(4 * speed)) === 0) {
      const p = track[trackIndex];
      if (p) flyTo(p.lon, p.lat, p.alt || 80, true);
    }
    if (!playing) {
      const btn = document.querySelector('#gisDock button[data-act="play"]');
      if (btn) btn.textContent = '播放';
    }
  }, Math.max(40, 250 / speed));
  const btn = document.querySelector('#gisDock button[data-act="play"]');
  if (btn) btn.textContent = '暂停';
}

async function loadReplay(id: number) {
  missionId = id;
  stopPlay();
  trackIndex = 0;
  track = [];
  replayNote = '正在加载航迹…';
  setStatus(replayNote);
  try {
    const [meta, nav, series] = await Promise.all([
      apiGet(`/mag/replay/meta?missionId=${id}&limit=800`) as Promise<Record<string, unknown>>,
      apiGet(`/mag/replay/nav?missionId=${id}&limit=800`) as Promise<Record<string, unknown>>,
      apiGet(`/mag/replay/series?missionId=${id}&limit=800`) as Promise<Record<string, unknown>>
    ]);
    const rows = (nav.navResults as unknown[]) || [];
    const magSeries = (series.series as Record<string, unknown[]>) || {};
    const magArr = (series.mag as unknown[]) || [];
    track = rows
      .map((raw, i) => {
        const row = raw as Record<string, unknown>;
        const lon = num(row.lon ?? row.longitude ?? row.lng);
        const lat = num(row.lat ?? row.latitude);
        let pointLon = lon;
        let pointLat = lat;
        if (pointLon == null || pointLat == null) {
          const coords = row.coordinates;
          if (Array.isArray(coords) && coords.length >= 2) {
            pointLon = num(coords[0]);
            pointLat = num(coords[1]);
          }
        }
        if (pointLon == null || pointLat == null) return null;
        const mx = num(magArr[i]);
        const mag =
          mx ??
          (magSeries.mag_x || magSeries.mag_y || magSeries.mag_z
            ? Math.hypot(num(magSeries.mag_x?.[i]) || 0, num(magSeries.mag_y?.[i]) || 0, num(magSeries.mag_z?.[i]) || 0)
            : num(row.deltaF ?? row.df ?? row.mag));
        return {
          lon: pointLon,
          lat: pointLat,
          alt: num(row.altitude ?? row.alt ?? row.height),
          mag
        };
      })
      .filter((p): p is TrackPoint => !!p);
    const name = String(meta.missionName || meta.missionCode || id);
    replayNote = track.length
      ? `${name} · ${track.length} 个航迹点`
      : `${name} · 当前任务没有航迹。选择别的任务，或在图层里看作业航线。`;
    setStatus(replayNote);
  } catch (err) {
    replayNote = err instanceof Error ? err.message : '航迹加载失败';
    setStatus(replayNote);
  }
  view.fitted = false;
  paint();
}

async function loadCoverage() {
  if (cells.length) return;
  const pageSize = 400;
  const first = (await apiGet(`/mag/coverage/list?pageNum=1&pageSize=${pageSize}`)) as { total?: number; rows?: Record<string, unknown>[] };
  const rows = [...(first.rows || [])];
  const total = Number(first.total) || rows.length;
  for (let page = 2; rows.length < total && page <= 8; page++) {
    const next = (await apiGet(`/mag/coverage/list?pageNum=${page}&pageSize=${pageSize}`)) as { rows?: Record<string, unknown>[] };
    if (!next.rows?.length) break;
    rows.push(...next.rows);
  }
  cells = rows
    .map((r) => ({
      lonMin: num(r.lonMin) ?? NaN,
      lonMax: num(r.lonMax) ?? NaN,
      latMin: num(r.latMin) ?? NaN,
      latMax: num(r.latMax) ?? NaN,
      sigma: num(r.sigmaNt) ?? 0
    }))
    .filter((c) => [c.lonMin, c.lonMax, c.latMin, c.latMax].every(Number.isFinite));
  cellsNote = cells.length
    ? `σ 格 ${cells.length}。这批格子在上海附近，和大蜀山图层不是同一范围。`
    : '没有可画的覆盖格。';
}

function defaultProject(): number | null {
  const f = features.find((x) => x.id === selectedId);
  if (f?.projectId != null) return f.projectId;
  const hit = features.find((x) => x.projectId != null);
  return hit?.projectId ?? null;
}

function geomTypeFor(toolName: Tool): string {
  if (toolName === 'line') return 'LineString';
  if (toolName === 'polygon') return 'Polygon';
  return 'Point';
}

function pickObjType(toolName: Tool): string {
  const want = toolName === 'line' ? '线' : toolName === 'polygon' ? '面' : '点';
  const found = types.find((t) => t.geom.includes(want) && (toolName !== 'note' || /note|标注/.test(t.objType + t.label)));
  if (toolName === 'note') return types.find((t) => t.objType === 'map_note')?.objType || found?.objType || 'map_note';
  return found?.objType || (toolName === 'line' ? 'route' : toolName === 'polygon' ? 'restricted_zone' : 'map_note');
}

async function commitDraft() {
  const kind = geomTypeFor(tool);
  if (kind === 'Point' && draft.length < 1) return;
  if (kind === 'LineString' && draft.length < 2) {
    setStatus('绘线至少两个点');
    return;
  }
  if (kind === 'Polygon' && draft.length < 3) {
    setStatus('绘面至少三个点');
    return;
  }
  let geometry: Geom;
  if (kind === 'Point') geometry = { type: 'Point', coordinates: draft[draft.length - 1] };
  else if (kind === 'LineString') geometry = { type: 'LineString', coordinates: draft.slice() };
  else geometry = { type: 'Polygon', coordinates: [[...draft, draft[0]] ] };
  const objType = pickObjType(tool);
  const payload = {
    objType,
    projectId: defaultProject(),
    name: `新${labelOf(objType)}`,
    geometry: JSON.stringify(geometry),
    altitudeMin: 0,
    altitudeMax: kind === 'Polygon' ? 50 : 30,
    status: 'active'
  };
  setStatus('正在保存…');
  try {
    await apiSend('POST', '/mag/spatial', payload);
    draft = [];
    await reloadSpatial();
    setStatus('已写入空间对象');
  } catch (err) {
    setStatus(err instanceof Error ? err.message : '保存失败');
  }
}

async function reloadSpatial() {
  const pageSize = 200;
  const first = (await apiGet(`/mag/spatial/list?pageNum=1&pageSize=${pageSize}`)) as { total?: number; rows?: Record<string, unknown>[] };
  const rows = [...(first.rows || [])];
  const total = Number(first.total) || rows.length;
  for (let page = 2; rows.length < total && page <= 20; page++) {
    const next = (await apiGet(`/mag/spatial/list?pageNum=${page}&pageSize=${pageSize}`)) as { rows?: Record<string, unknown>[] };
    if (!next.rows?.length) break;
    rows.push(...next.rows);
  }
  features = rows.map(normalizeSpatial).filter((f) => Number.isFinite(f.id) && f.status !== 'deleted');
  for (const f of features) if (!enabled.has(f.objType) && buildingsOn) enabled.add(f.objType);
  if (!buildingsOn) {
    for (const f of features) if (isBuildingType(f.objType)) enabled.delete(f.objType);
  }
  paint();
}

async function saveSelected() {
  const f = features.find((x) => x.id === selectedId);
  if (!f) {
    setStatus('先在图上点选对象');
    return;
  }
  const name = (document.getElementById('gisName') as HTMLInputElement | null)?.value.trim() || f.name;
  const objType = (document.getElementById('gisType') as HTMLSelectElement | null)?.value || f.objType;
  const altitudeMin = num((document.getElementById('gisAltMin') as HTMLInputElement | null)?.value) ?? f.altitudeMin;
  const altitudeMax = num((document.getElementById('gisAltMax') as HTMLInputElement | null)?.value) ?? f.altitudeMax;
  try {
    await apiSend('PUT', '/mag/spatial', {
      id: f.id,
      name,
      objType,
      projectId: f.projectId,
      code: f.code,
      description: f.description,
      geometry: JSON.stringify(f.geometry),
      altitudeMin,
      altitudeMax,
      status: f.status || 'active',
      attrs: f.attrs
    });
    await reloadSpatial();
    selectedId = f.id;
    setStatus(`已保存 ${name}`);
    paint();
  } catch (err) {
    setStatus(err instanceof Error ? err.message : '保存失败');
  }
}

async function deleteSelected() {
  const f = features.find((x) => x.id === selectedId);
  if (!f) {
    setStatus('先点选要删除的对象');
    return;
  }
  if (!window.confirm(`删除「${f.name}」？此操作会写入数据库。`)) return;
  try {
    await apiSend('DELETE', `/mag/spatial/${f.id}`);
    selectedId = null;
    await reloadSpatial();
    setStatus('已删除');
  } catch (err) {
    setStatus(err instanceof Error ? err.message : '删除失败');
  }
}

function hitFeature(px: number, py: number): Spatial | null {
  const { w, h } = cssSize();
  let best: { f: Spatial; d: number } | null = null;
  for (const f of visibleFeatures()) {
    const g = f.geometry;
    if (!g) continue;
    if (g.type === 'Point') {
      const p = g.coordinates as number[];
      const [x, y] = project(Number(p[0]), Number(p[1]), w, h);
      const d = Math.hypot(x - px, y - py);
      if (d < 12 && (!best || d < best.d)) best = { f, d };
      continue;
    }
    let near = false;
    let inside = false;
    eachLine(g, (line) => {
      for (let i = 1; i < line.length; i++) {
        const a = project(Number(line[i - 1][0]), Number(line[i - 1][1]), w, h);
        const b = project(Number(line[i][0]), Number(line[i][1]), w, h);
        const d = segDist(px, py, a[0], a[1], b[0], b[1]);
        if (d < 8) near = true;
      }
      if ((g.type === 'Polygon' || g.type === 'MultiPolygon') && pointInRing(px, py, line, w, h)) inside = true;
    });
    if ((near || inside) && (!best || 0 < best.d)) best = { f, d: near ? 0 : 1 };
  }
  return best?.f || null;
}

function segDist(px: number, py: number, x1: number, y1: number, x2: number, y2: number): number {
  const dx = x2 - x1;
  const dy = y2 - y1;
  const len = dx * dx + dy * dy || 1;
  let t = ((px - x1) * dx + (py - y1) * dy) / len;
  t = Math.max(0, Math.min(1, t));
  return Math.hypot(px - (x1 + t * dx), py - (y1 + t * dy));
}

function pointInRing(px: number, py: number, ring: number[][], w: number, h: number): boolean {
  let inside = false;
  for (let i = 1; i < ring.length; i++) {
    const a = project(Number(ring[i - 1][0]), Number(ring[i - 1][1]), w, h);
    const b = project(Number(ring[i][0]), Number(ring[i][1]), w, h);
    if (a[1] > py !== b[1] > py && px < ((b[0] - a[0]) * (py - a[1])) / (b[1] - a[1] || 1e-9) + a[0]) inside = !inside;
  }
  return inside;
}

function nearestVertex(f: Spatial, px: number, py: number): number | null {
  const { w, h } = cssSize();
  let best = 12;
  let at: number | null = null;
  let index = 0;
  eachLine(f.geometry, (line) => {
    const limit = f.geometry?.type.includes('Polygon') ? Math.max(0, line.length - 1) : line.length;
    for (let i = 0; i < limit; i++) {
      const [x, y] = project(Number(line[i][0]), Number(line[i][1]), w, h);
      const d = Math.hypot(x - px, y - py);
      if (d < best) {
        best = d;
        at = index + i;
      }
    }
    index += line.length;
  });
  return at;
}

function vertexLonLat(f: Spatial, flatIndex: number): { line: number[][]; index: number } | null {
  let cursor = 0;
  let found: { line: number[][]; index: number } | null = null;
  eachLine(f.geometry, (line) => {
    if (found) return;
    if (flatIndex < cursor + line.length) found = { line, index: flatIndex - cursor };
    cursor += line.length;
  });
  return found;
}

async function loadAll() {
  try {
    const [typeData, spatialFirst, missionPage, pos, metric, prod, boot, region] = await Promise.all([
      apiGet('/mag/gis/types') as Promise<{ catalog?: Array<{ types?: Array<Record<string, unknown>> }> }>,
      apiGet('/mag/spatial/list?pageNum=1&pageSize=200') as Promise<{ total?: number; rows?: Record<string, unknown>[] }>,
      apiGet('/mag/mission/list?pageNum=1&pageSize=50') as Promise<{ rows?: Record<string, unknown>[] }>,
      apiGet('/mag/monitor/positions') as Promise<{ devices?: Record<string, unknown>[] }>,
      apiGet('/mag/monitor/metrics') as Promise<Record<string, unknown>>,
      apiGet('/mag/mapprod/list?pageNum=1&pageSize=20') as Promise<{ rows?: Record<string, unknown>[] }>,
      apiGet('/mag/magmap/bootstrap') as Promise<{ history?: Record<string, unknown>[] }>,
      apiGet('/mag/gis/tree') as Promise<TreeNode[]>
    ]);
    const palette = ['#3d8bfd', '#2dd4a8', '#f0c14a', '#e07a3d', '#c084fc', '#f07178', '#7ec8ff', '#9aa7b8'];
    types = [];
    (typeData.catalog || []).forEach((cat) => {
      (cat.types || []).forEach((t, i) => {
        types.push({
          objType: String(t.objType),
          label: String(t.label || t.objType),
          color: typeof t.color === 'string' && t.color ? t.color : palette[i % palette.length],
          geom: String(t.geom || '')
        });
      });
    });
    const rows = [...(spatialFirst.rows || [])];
    const total = Number(spatialFirst.total) || rows.length;
    for (let page = 2; rows.length < total && page <= 20; page++) {
      const next = (await apiGet(`/mag/spatial/list?pageNum=${page}&pageSize=200`)) as { rows?: Record<string, unknown>[] };
      if (!next.rows?.length) break;
      rows.push(...next.rows);
    }
    features = rows.map(normalizeSpatial).filter((f) => Number.isFinite(f.id) && f.status !== 'deleted');
    enabled = new Set(features.map((f) => f.objType));
    missions = (missionPage.rows || []).map((m) => ({
      id: Number(m.id),
      name: String(m.name || ''),
      code: String(m.code || m.id),
      status: String(m.status || ''),
      projectId: num(m.projectId)
    }));
    devices = (pos.devices || [])
      .map((d) => {
        const lon = num(d.lon);
        const lat = num(d.lat);
        if (lon == null || lat == null) return null;
        const mx = num(d.magX);
        const my = num(d.magY);
        const mz = num(d.magZ);
        return {
          deviceId: Number(d.deviceId),
          deviceSn: String(d.deviceSn || d.deviceId),
          onlineStatus: String(d.onlineStatus || ''),
          lon,
          lat,
          alt: num(d.alt),
          heading: num(d.heading),
          mag: mx == null && my == null && mz == null ? null : Math.hypot(mx || 0, my || 0, mz || 0)
        };
      })
      .filter((d): d is Device => !!d);
    selectedDevice = devices[0]?.deviceId || 0;
    metrics = metric;
    products = (prod.rows || []).map((p) => ({
      name: String(p.name || ''),
      version: String(p.version || ''),
      status: String(p.status || ''),
      coverageRatio: String(p.coverageRatio ?? '')
    }));
    history = (boot.history || []).map((h) => ({
      version: String(h.version || ''),
      status: String(h.status || ''),
      publishDate: String(h.publishDate || ''),
      sourceTask: String(h.sourceTask || '')
    }));
    tree = Array.isArray(region) ? region : [];
    const prefer = missions.find((m) => m.code.includes('MAP-DS-2026-1201')) || missions[0];
    const summary = `图层 ${features.length} · 任务 ${missions.length} · 设备 ${devices.length}`;
    setStatus(summary);
    paint();
    if (prefer) await loadReplay(prefer.id);
    else {
      view.fitted = false;
      paint();
    }
    if (mode !== 'replay') setStatus(summary);
  } catch (err) {
    setStatus(err instanceof Error ? err.message : 'GIS 数据读取失败');
    paint();
  }
}

function onDockClick(ev: Event) {
  const target = ev.target as HTMLElement | null;
  if (!target) return;
  const modeBtn = target.closest('button[data-mode]') as HTMLElement | null;
  const nextMode = modeBtn?.dataset.mode;
  if (nextMode === 'layers' || nextMode === 'replay' || nextMode === 'monitor' || nextMode === 'dash') {
    mode = nextMode;
    view.fitted = false;
    paint();
    return;
  }
  const layer = target.closest('.gis-layer') as HTMLElement | null;
  if (layer?.dataset.flag) {
    toggleOverlay(layer.dataset.flag);
    return;
  }
  const typeRow = target.closest('#gisLeftBody tr[data-type], .gis-layer[data-type]') as HTMLElement | null;
  if (typeRow?.dataset.type) {
    const kind = typeRow.dataset.type;
    if (enabled.has(kind)) enabled.delete(kind);
    else enabled.add(kind);
    buildingsOn = features.every((f) => !isBuildingType(f.objType) || enabled.has(f.objType));
    paint();
    return;
  }
  const toolBtn = target.closest('button[data-tool]') as HTMLElement | null;
  if (toolBtn?.dataset.tool) {
    tool = toolBtn.dataset.tool as Tool;
    draft = [];
    paint();
    return;
  }
  const camBtn = target.closest('button[data-cam]') as HTMLElement | null;
  if (camBtn?.dataset.cam) {
    cam = camBtn.dataset.cam as Cam;
    paint();
    flySelected();
    return;
  }
  const devBtn = target.closest('[data-device]') as HTMLElement | null;
  if (devBtn?.dataset.device) {
    selectedDevice = Number(devBtn.dataset.device);
    paint();
    const d = devices.find((x) => x.deviceId === selectedDevice);
    if (d) flyTo(d.lon, d.lat, d.alt || 80);
    return;
  }
  const act = (target.closest('[data-act]') as HTMLElement | null)?.dataset.act;
  if (!act) return;
  if (act === 'collapse-left') {
    leftOpen = !leftOpen;
    paint();
  } else if (act === 'collapse-right') {
    rightOpen = !rightOpen;
    paint();
  }   else if (act === 'fly') flySelected();
  else if (act === 'dual') {
    dualOn = !dualOn;
    view.fitted = false;
    setStatus(dualOn ? '双屏：左侧二维地图，右侧仍是像素流' : '已关闭双屏');
    paint();
  } else if (act === 'tools') {
    toolsOpen = !toolsOpen;
    view.fitted = false;
    setStatus(toolsOpen ? '绘制会写入空间对象，双屏地图已打开' : '已关闭绘制');
    paint();
  } else if (act === 'terrain') {
    terrainOn = !terrainOn;
    setStatus(terrainOn ? '已打开经纬格网。二维视图没有地形高程，高度仍用对象保存的上下限。' : '已关闭经纬格网');
    syncToggles();
    draw();
  } else if (act === 'buildings') {
    buildingsOn = !buildingsOn;
    for (const f of features) {
      if (!isBuildingType(f.objType)) continue;
      if (buildingsOn) enabled.add(f.objType);
      else enabled.delete(f.objType);
    }
    setStatus(buildingsOn ? '白膜图层已打开' : '白膜图层已关闭');
    paint();
  } else if (act === 'shot') {
    const canvas = document.getElementById('gisCanvas') as HTMLCanvasElement | null;
    if (!canvas) return;
    const a = document.createElement('a');
    a.href = canvas.toDataURL('image/png');
    a.download = 'gis-map.png';
    a.click();
    setStatus('已导出当前二维视图');
  } else if (act === 'profile') {
    profileOn = !profileOn;
    setStatus(profileOn ? '剖面显示对象保存的高度下限和上限' : '已关闭剖面');
    paint();
  } else if (act === 'heights') {
    heightsOn = !heightsOn;
    syncToggles();
    draw();
  } else if (act === 'df') {
    dfOn = !dfOn;
    setStatus(dfOn ? 'ΔF 图使用航迹磁测。没有 ΔF 字段时显示磁场模值；空序列会写明没有磁测。' : '已关闭 ΔF');
    paint();
  } else if (act === 'color') {
    colorOn = !colorOn;
    syncToggles();
    if (colorOn) {
      setStatus('正在加载色面…');
      loadCoverage()
        .then(() => {
          setStatus(cellsNote);
          paint();
        })
        .catch((err) => setStatus(err instanceof Error ? err.message : '色面加载失败'));
    } else {
      setStatus('已关闭色面');
      placeMap();
    }
  } else if (act === 'fit-sigma') {
    const pts = cells.map((c) => [(c.lonMin + c.lonMax) / 2, (c.latMin + c.latMax) / 2] as [number, number]);
    fitTo(pts);
    draw();
    setStatus(cellsNote || '已定位到色面');
  } else if (act === 'fit-scene') {
    view.fitted = false;
    fitTo(collectFitPoints());
    draw();
  } else if (act === 'play') {
    if (playing) {
      stopPlay();
      const btn = document.querySelector('#gisDock button[data-act="play"]');
      if (btn) btn.textContent = '播放';
    } else startPlay();
  } else if (act === 'prev') {
    stopPlay();
    trackIndex = Math.max(0, trackIndex - 1);
    paintRight();
    draw();
    const p = track[trackIndex];
    if (p) flyTo(p.lon, p.lat, p.alt || 80);
  } else if (act === 'next') {
    stopPlay();
    trackIndex = Math.min(track.length - 1, trackIndex + 1);
    paintRight();
    draw();
    const p = track[trackIndex];
    if (p) flyTo(p.lon, p.lat, p.alt || 80);
  } else if (act === 'finish') void commitDraft();
  else if (act === 'delete') void deleteSelected();
  else if (act === 'save') void saveSelected();
}

function onDockChange(ev: Event) {
  const target = ev.target as HTMLElement | null;
  if (!target) return;
  if (target.id === 'gisProject') {
    projectFilter = (target as HTMLSelectElement).value;
    view.fitted = false;
    paintLeft();
    placeMap();
  } else if (target.id === 'gisProdStatus') {
    prodStatus = (target as HTMLSelectElement).value;
    paintLeft();
  } else if (target.id === 'gisFilter') {
    nameFilter = (target as HTMLInputElement).value;
    paintLeft();
    placeMap();
  } else if (target.id === 'gisMission') {
    const id = Number((target as HTMLSelectElement).value);
    if (id) void loadReplay(id);
  } else if (target.id === 'gisSpeed') {
    speed = Number((target as HTMLSelectElement).value) || 1;
    if (playing) startPlay();
  } else if (target instanceof HTMLInputElement && target.dataset.type) {
    if (target.checked) enabled.add(target.dataset.type);
    else enabled.delete(target.dataset.type);
    buildingsOn = features.every((f) => !isBuildingType(f.objType) || enabled.has(f.objType));
    syncToggles();
    draw();
  } else if (target.id === 'gisScrub') {
    stopPlay();
    trackIndex = Number((target as HTMLInputElement).value) || 0;
    draw();
    const p = track[trackIndex];
    if (p) flyTo(p.lon, p.lat, p.alt || 80);
  }
}

function canvasPoint(ev: PointerEvent): { x: number; y: number } | null {
  const canvas = document.getElementById('gisCanvas') as HTMLCanvasElement | null;
  if (!canvas) return null;
  const r = canvas.getBoundingClientRect();
  return { x: ev.clientX - r.left, y: ev.clientY - r.top };
}

function onPointerDown(ev: PointerEvent) {
  if ((ev.target as HTMLElement).id !== 'gisCanvas') return;
  ev.stopPropagation();
  const pt = canvasPoint(ev);
  if (!pt) return;
  drag.kind = 'down';
  drag.x = pt.x;
  drag.y = pt.y;
  drag.cx = view.cx;
  drag.cy = view.cy;
  const canvas = ev.target as HTMLElement;
  canvas.setPointerCapture(ev.pointerId);
  if (tool === 'edit' && selectedId != null) {
    const f = features.find((x) => x.id === selectedId);
    const at = f ? nearestVertex(f, pt.x, pt.y) : null;
    if (f && at != null) {
      drag.kind = 'vertex';
      drag.id = f.id;
      drag.at = at;
    }
  } else if (tool === 'pan') drag.kind = 'pan';
}

function onPointerMove(ev: PointerEvent) {
  if (!drag.kind || drag.kind === 'down') return;
  const pt = canvasPoint(ev);
  if (!pt) return;
  if (drag.kind === 'pan') {
    view.cx = drag.cx - (pt.x - drag.x) / view.ppm;
    view.cy = drag.cy + (pt.y - drag.y) / view.ppm;
    draw();
  } else if (drag.kind === 'vertex' && drag.id != null && drag.at != null) {
    const f = features.find((x) => x.id === drag.id);
    const loc = f ? vertexLonLat(f, drag.at) : null;
    if (f && loc) {
      const { w, h } = cssSize();
      const [lon, lat] = unproject(pt.x, pt.y, w, h);
      loc.line[loc.index][0] = lon;
      loc.line[loc.index][1] = lat;
      const ring = loc.line;
      if (f.geometry?.type.includes('Polygon') && (loc.index === 0 || loc.index === ring.length - 1)) {
        ring[0][0] = lon;
        ring[0][1] = lat;
        ring[ring.length - 1][0] = lon;
        ring[ring.length - 1][1] = lat;
      }
      draw();
    }
  }
}

async function onPointerUp(ev: PointerEvent) {
  if ((ev.target as HTMLElement).id !== 'gisCanvas') {
    drag.kind = '';
    return;
  }
  const pt = canvasPoint(ev);
  const kind = drag.kind;
  const moved = pt ? Math.hypot(pt.x - drag.x, pt.y - drag.y) > 4 : false;
  const vertexId = drag.id;
  drag.kind = '';
  if (!pt) return;
  if (kind === 'vertex' && moved && vertexId != null) {
    const f = features.find((x) => x.id === vertexId);
    if (!f) return;
    try {
      await apiSend('PUT', '/mag/spatial', {
        id: f.id,
        name: f.name,
        objType: f.objType,
        projectId: f.projectId,
        geometry: JSON.stringify(f.geometry),
        altitudeMin: f.altitudeMin,
        altitudeMax: f.altitudeMax,
        status: f.status || 'active'
      });
      setStatus(`已更新「${f.name}」的节点`);
    } catch (err) {
      setStatus(err instanceof Error ? err.message : '节点保存失败');
    }
    return;
  }
  if (kind === 'pan' && moved) return;
  const { w, h } = cssSize();
  const [lon, lat] = unproject(pt.x, pt.y, w, h);
  if (tool === 'point' || tool === 'note') {
    draft = [[lon, lat]];
    await commitDraft();
    return;
  }
  if (tool === 'line' || tool === 'polygon') {
    draft.push([lon, lat]);
    setStatus(tool === 'line' ? `绘线 ${draft.length} 点，完成后点「完成」` : `绘面 ${draft.length} 点，完成后点「完成」`);
    draw();
    return;
  }
  const hit = hitFeature(pt.x, pt.y);
  selectedId = hit?.id ?? null;
  paint();
  if (hit) {
    const c = centroid(hit);
    setStatus(`${hit.name} · ${labelOf(hit.objType)}`);
    if (c) flyTo(c[0], c[1], hit.altitudeMax || 40);
  }
}

const CSS = `
body.gis-fused #hideEngLeft,body.gis-fused #hideEngRight,body.gis-fused #hideEngActions{display:none !important;}
#gisDock{position:fixed;inset:0;z-index:80;pointer-events:none;font-family:"Noto Sans SC","Microsoft YaHei",sans-serif;color:#d7e8f5;}
#gisDock button,#gisDock input,#gisDock select{width:auto;text-align:center;background:rgba(10,30,50,.45);color:#d7e8f5;border:none;border-radius:0;padding:6px 8px;font-size:12px;font-family:inherit;box-shadow:inset 0 0 0 1px rgba(0,229,255,.12);}
#gisDock button{cursor:pointer;}
#gisDock button.is-on{background:linear-gradient(180deg,#1bb0ff,#0b63c4);color:#fff;box-shadow:0 0 10px rgba(26,168,255,.35);}
#gisDock input,#gisDock select{text-align:left;background:rgba(6,24,42,.72);color:#d7e8f5;}
#gisDock.is-off{display:none !important;}
#gisLeft{position:fixed;left:36px;top:78px;bottom:96px;width:380px;z-index:81;display:flex;flex-direction:column;pointer-events:auto;background:rgba(8,18,32,.62);border:1px solid rgba(0,229,255,.14);border-radius:10px;backdrop-filter:blur(16px);}
#gisRight{position:fixed;right:16px;top:78px;width:168px;max-height:calc(100vh - 190px);z-index:81;display:flex;flex-direction:column;pointer-events:auto;background:rgba(12,22,34,.45);backdrop-filter:blur(16px);box-shadow:inset 0 0 0 1px rgba(0,229,255,.14);}
#gisHead,#gisDock .gis-head{display:flex;align-items:center;gap:6px;padding:10px 12px 4px;color:#e8f4ff;font-size:14px;}
#gisDock .gis-head.sub{padding:8px 0 0;}
#gisDock .car{color:#00e5ff;}
#gisTabs{display:flex;gap:0;padding:0 8px 6px;}
#gisTabs button{flex:1;height:28px;padding:0;font-size:12px;}
#gisLeftBody,#gisRightBody{flex:1;min-height:0;overflow:auto;padding:0 8px 10px;display:flex;flex-direction:column;gap:8px;}
#gisStatus{flex:none;padding:6px 10px 8px;color:#9fc2da;font-size:11px;line-height:1.4;}
#gisPills{position:fixed;right:200px;bottom:96px;z-index:90;display:flex;flex-direction:column;gap:8px;pointer-events:auto;}
#gisPills button{min-width:132px;height:36px;border:none;border-radius:18px;padding:0 14px;font-weight:600;color:#06304a;background:linear-gradient(180deg,#7ef0ff,#2bb8e8);box-shadow:0 0 14px rgba(0,229,255,.35), inset 0 1px 0 rgba(255,255,255,.45);}
#gisPills button.is-off{background:linear-gradient(180deg,#6a8798,#3a5568);color:#d7e8f5;box-shadow:none;}
#gisMapFloat,#gisCanvas{display:none !important;}
#gisDock .gis-label{font-size:12px;color:#00e5ff;}
#gisDock .gis-hint{margin:0;font-size:11px;color:#9fc2da;line-height:1.45;}
#gisDock .gis-row{display:flex;flex-wrap:wrap;gap:6px;}
#gisDock .gis-row2{display:grid;grid-template-columns:1fr 1fr;gap:6px;}
#gisDock .gis-block{display:flex;flex-direction:column;gap:6px;}
#gisDock label{font-size:11px;color:#9fc2da;display:flex;flex-direction:column;gap:4px;}
#gisDock .gis-search{display:flex;gap:6px;}
#gisDock .gis-search input,#gisDock .gis-search select{flex:1;min-width:0;width:auto;height:28px;}
#gisDock .gis-table-wrap{overflow:auto;max-height:240px;}
#gisDock .gis-table{width:100%;border-collapse:collapse;font-size:11px;}
#gisDock .gis-table thead th{position:sticky;top:0;background:linear-gradient(180deg,#1a8fff,#0d5fb8);color:#fff;font-weight:600;padding:7px 6px;text-align:left;}
#gisDock .gis-table tbody td{padding:7px 6px;color:#e8f4ff;border-bottom:1px solid rgba(0,229,255,.08);white-space:nowrap;overflow:hidden;text-overflow:ellipsis;max-width:120px;}
#gisDock .gis-table tbody tr:nth-child(even){background:rgba(0,40,70,.22);}
#gisDock .gis-table tbody tr:hover{background:rgba(0,80,120,.28);cursor:pointer;}
#gisDock .gis-table tbody tr.is-on{background:rgba(0,120,180,.35);}
#gisDock .gis-pager{display:flex;justify-content:space-between;font-size:11px;color:#9fc2da;}
#gisDock .gis-acards{display:grid;grid-template-columns:repeat(3,1fr);gap:8px;}
#gisDock .gis-acard{background:rgba(0,30,50,.4);box-shadow:inset 0 0 0 1px rgba(0,229,255,.1);padding:8px 6px;text-align:center;}
#gisDock .gis-acard span{display:block;font-size:11px;color:#9fc2da;}
#gisDock .gis-acard b{font-size:18px;color:#00e5ff;}
#gisDock .gis-acard.warn b{color:#ff9a3c;}
#gisDock .gis-acard.hot b{color:#ff5b5b;}
#gisDock .swatch{width:8px;height:8px;display:inline-block;margin-right:4px;}
#gisDock .gis-layer{display:flex;align-items:center;justify-content:space-between;gap:6px;padding:9px 12px;font-size:12px;color:#e8f4ff;cursor:pointer;border-bottom:1px solid rgba(0,229,255,.06);}
#gisDock .gis-layer:hover{background:rgba(0,70,100,.35);}
#gisDock .gis-layer .l{display:flex;align-items:center;gap:6px;min-width:0;}
#gisDock .gis-layer em{color:#9fc2da;font-style:normal;font-size:11px;}
#gisDock .chk{width:14px;height:14px;flex:none;border:1px solid rgba(120,190,255,.5);background:rgba(6,24,42,.7);display:inline-flex;align-items:center;justify-content:center;font-size:9px;color:#1a1200;}
#gisDock .chk.on{background:linear-gradient(180deg,#f2c531,#c99612);border-color:#f2c531;}
#gisLeftBody canvas{width:100%;height:120px;background:#061422;border:1px solid rgba(0,229,255,.18);}
#gisDock input[type="range"]{width:100%;}
`;

export function installGisDock(next: GisBridge) {
  if (document.getElementById('gisDock') || document.body.classList.contains('ps-embed')) return;
  bridge = next;
  const style = document.createElement('style');
  style.textContent = CSS;
  document.head.appendChild(style);
  const root = document.createElement('div');
  root.id = 'gisDock';
  root.classList.add('is-off');
  root.innerHTML = `
    <aside id="gisLeft">
      <div id="gisHead"><span class="car">»</span><b id="gisLeftTitle">磁图产品台账</b></div>
      <div id="gisTabs">
        <button type="button" data-mode="dash" class="is-on">磁图</button>
        <button type="button" data-mode="layers">图层</button>
        <button type="button" data-mode="replay">回放</button>
        <button type="button" data-mode="monitor">监控</button>
      </div>
      <div id="gisLeftBody"></div>
      <div id="gisStatus"></div>
    </aside>
    <aside id="gisRight"><div id="gisRightBody"></div></aside>
    <div id="gisPills">
      <button type="button" data-act="fly">飞行</button>
      <button type="button" data-act="color" class="is-off">色面</button>
      <button type="button" data-act="profile" class="is-off">剖面</button>
      <button type="button" data-act="buildings">白膜</button>
    </div>`;
  document.body.appendChild(root);
  root.addEventListener('click', onDockClick);
  root.addEventListener('change', onDockChange);
  root.addEventListener('input', (ev) => {
    const t = ev.target as HTMLInputElement;
    if (t.id === 'gisScrub') {
      trackIndex = Number(t.value) || 0;
      draw();
    }
  });
  root.addEventListener('keydown', (ev) => {
    const t = ev.target as HTMLInputElement;
    if (t.id === 'gisFilter' && ev.key === 'Enter') {
      nameFilter = t.value;
      paintLeft();
      placeMap();
    }
  });
  for (const type of ['pointerdown', 'pointermove', 'pointerup', 'wheel', 'mousedown', 'click', 'dblclick'] as const) {
    root.addEventListener(type, (ev) => ev.stopPropagation());
  }
  root.addEventListener('pointerdown', onPointerDown);
  root.addEventListener('pointermove', onPointerMove);
  root.addEventListener('pointerup', onPointerUp);
  root.addEventListener(
    'wheel',
    (ev) => {
      if ((ev.target as HTMLElement).id !== 'gisCanvas') return;
      ev.preventDefault();
      const pt = canvasPoint(ev as unknown as PointerEvent);
      if (!pt) return;
      const { w, h } = cssSize();
      const [lon, lat] = unproject(pt.x, pt.y, w, h);
      const factor = ev.deltaY > 0 ? 0.85 : 1.18;
      view.ppm = Math.max(1e-8, Math.min(5, view.ppm * factor));
      const mx = mercX(lon);
      const my = mercY(lat);
      view.cx = mx - (pt.x - w / 2) / view.ppm;
      view.cy = my + (pt.y - h / 2) / view.ppm;
      draw();
    },
    { passive: false }
  );
  root.addEventListener('dblclick', (ev) => {
    if ((ev.target as HTMLElement).id !== 'gisCanvas') return;
    if (tool !== 'line' && tool !== 'polygon') return;
    if (draft.length >= 2) {
      const a = draft[draft.length - 1];
      const b = draft[draft.length - 2];
      if (Math.abs(a[0] - b[0]) < 1e-8 && Math.abs(a[1] - b[1]) < 1e-8) draft.pop();
    }
    void commitDraft();
  });
  window.addEventListener('resize', resizeCanvas);
  paint();

  let openedOnce = false;
  const setOpen = (on: boolean) => {
    root.classList.toggle('is-off', !on);
    document.body.classList.toggle('gis-fused', on);
    if (!on) {
      document.body.classList.remove('mode-hide-eng');
      overlaySig = '';
      pushOverlay(true);
    }
    if (on) {
      if (!openedOnce) {
        openedOnce = true;
        void loadAll();
      } else {
        requestAnimationFrame(resizeCanvas);
      }
    }
    return on;
  };
  const page = window as Window & {
    setGisDockOpen?: (on: boolean) => boolean;
    toggleGisDock?: () => boolean;
  };
  page.setGisDockOpen = setOpen;
  page.toggleGisDock = () => setOpen(root.classList.contains('is-off'));
}
