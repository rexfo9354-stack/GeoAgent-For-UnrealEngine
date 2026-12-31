/**
 * 复用 8092 /pp/gis-map 的 GisMapAskPanel + ChatRobotFab：样式与交互对齐。
 * 问答走 /mag-proxy/mag/agent/gis-ask；场景指令转像素流 VIEW_CONTROL / MODEL_HIGHLIGHT。
 */
(function () {
  const PROXY = '/mag-proxy/mag/agent/gis-ask';
  const CONV_KEY = 'mag.gisAsk.conversationId';
  const FAB_POS_KEY = 'mag.gisAsk.fabPos';
  const FAB_SCALE = 0.7; /* 相对原尺寸缩小 30% */
  const PHRASES = [
    { text: '有问题？', sub: '问智航' },
    { text: '需要帮助？', sub: '知识、设备、场景' },
    { text: '说说看', sub: '切屏、飞行、聚焦' },
    { text: '智航在线', sub: '地磁 GIS 助手' }
  ];

  if (document.getElementById('magGisAgent')) return;

  const root = document.createElement('div');
  root.id = 'magGisAgent';
  root.innerHTML = [
    '<button type="button" class="chat-fab" id="magAgentFab" title="智航对话" aria-label="智航对话">',
    '  <span class="fab-tip">',
    '    <span class="fab-tip-status"><i></i>智航在线</span>',
    '    <b>需要我做什么？</b>',
    '    <span class="fab-tip-body">点击开始对话，可问知识、查设备，或控制场景。</span>',
    '    <span class="fab-tip-chips"><em>知识</em><em>场景</em></span>',
    '  </span>',
    '  <span class="fab-orb">',
    '    <span class="ring dash"></span>',
    '    <span class="ring pulse"></span>',
    '    <span class="glow"></span>',
    '    <span class="ring hover-a"></span>',
    '    <span class="ring hover-b"></span>',
    '    <span class="face">',
    '      <span class="face-bg"></span>',
    '      <span class="face-sheen"></span>',
    '      <svg class="fab-bot" viewBox="0 0 64 64" fill="none" aria-hidden="true">',
    '        <rect x="14" y="18" width="36" height="32" rx="8" fill="currentColor" fill-opacity="0.95"></rect>',
    '        <line x1="32" y1="18" x2="32" y2="10" stroke="currentColor" stroke-width="2.5" stroke-linecap="round"></line>',
    '        <circle class="antenna" cx="32" cy="8" r="4" fill="currentColor"></circle>',
    '        <circle cx="24" cy="32" r="5" fill="#0a0f14"></circle>',
    '        <circle cx="40" cy="32" r="5" fill="#0a0f14"></circle>',
    '        <circle class="eye eye-l" cx="24" cy="32" r="2.5" fill="#3AF2C2"></circle>',
    '        <circle class="eye eye-r" cx="40" cy="32" r="2.5" fill="#3AF2C2"></circle>',
    '        <rect class="mouth-idle" x="24" y="42" width="16" height="4" rx="2" fill="#3AF2C2" fill-opacity="0.8"></rect>',
    '        <g class="mouth-bars">',
    '          <rect class="bar" x="20" y="38" width="3" height="8" rx="1.5" fill="#3AF2C2"></rect>',
    '          <rect class="bar" x="26" y="36" width="3" height="10" rx="1.5" fill="#3AF2C2"></rect>',
    '          <rect class="bar" x="32" y="35" width="3" height="11" rx="1.5" fill="#3AF2C2"></rect>',
    '          <rect class="bar" x="38" y="37" width="3" height="9" rx="1.5" fill="#3AF2C2"></rect>',
    '        </g>',
    '        <rect x="6" y="26" width="8" height="16" rx="3" fill="currentColor" fill-opacity="0.7"></rect>',
    '        <rect x="50" y="26" width="8" height="16" rx="3" fill="currentColor" fill-opacity="0.7"></rect>',
    '      </svg>',
    '      <span class="live"><i></i></span>',
    '    </span>',
    '  </span>',
    '  <span class="fab-copy" id="magFabCopy"><b></b><small></small></span>',
    '  <span class="fab-meter"><i id="magFabMeter"></i></span>',
    '</button>',
    '<aside class="gis-rail" id="magAgentRail" hidden>',
    '  <header class="gis-head">',
    '    <div><div class="gis-title">智航对话</div><div class="gis-sub">地磁智航 · GIS</div></div>',
    '    <div class="gis-actions">',
    '      <button type="button" class="gis-icon" data-act="reset" title="新会话" aria-label="新会话">',
    '        <svg viewBox="0 0 1024 1024" width="14" height="14" aria-hidden="true"><path fill="currentColor" d="M480 480V128a32 32 0 0 1 64 0v352h352a32 32 0 1 1 0 64H544v352a32 32 0 1 1-64 0V544H128a32 32 0 0 1 0-64z"></path></svg>',
    '      </button>',
    '      <button type="button" class="gis-icon" data-act="close" title="收起" aria-label="收起">',
    '        <svg viewBox="0 0 1024 1024" width="14" height="14" aria-hidden="true"><path fill="currentColor" d="M764.288 214.592 512 466.88 259.712 214.592a31.936 31.936 0 0 0-45.12 45.12L466.752 512 214.528 764.224a31.936 31.936 0 1 0 45.12 45.184L512 557.184l252.288 252.288a31.936 31.936 0 0 0 45.12-45.12L557.12 512.064l252.288-252.352a31.936 31.936 0 1 0-45.12-45.184z"></path></svg>',
    '      </button>',
    '    </div>',
    '  </header>',
    '  <div class="gis-chips">',
    '    <button type="button" class="chip" data-mode="knowledge">知识</button>',
    '    <button type="button" class="chip" data-mode="business">业务</button>',
    '    <button type="button" class="chip" data-mode="scene">场景</button>',
    '  </div>',
    '  <div class="gis-list" id="magAgentList"></div>',
    '  <footer class="gis-foot">',
    '    <textarea id="magAgentInput" class="gis-input" rows="2" placeholder="输入问题，Enter 发送"></textarea>',
    '    <button type="button" class="gis-send" id="magAgentSend" disabled>发送</button>',
    '  </footer>',
    '</aside>'
  ].join('');

  const style = document.createElement('style');
  style.textContent = [
    '#magGisAgent{',
    '  --hud-accent:#00d4ff;--hud-accent-dim:rgba(0,212,255,.12);--hud-border:#1e3a5f;',
    '  --hud-glow:0 0 12px rgba(0,212,255,.15);--hud-mono:Consolas,"Cascadia Mono","Segoe UI",monospace;',
    '  --hud-muted:#6b8299;--hud-panel:#0c1018;--hud-panel2:#111820;--hud-text:#e8f0fe;',
    '  font-family:"Noto Sans SC","Microsoft YaHei",sans-serif;pointer-events:none;',
    '}',
    '#magGisAgent *{box-sizing:border-box;}',
    '#magGisAgent .chat-fab,#magGisAgent .gis-rail{pointer-events:auto;}',

    /* ChatRobotFab — from 8092；整体缩小 30%，可拖拽 */
    '#magGisAgent .chat-fab{position:fixed;right:24px;bottom:88px;z-index:1500;width:' + Math.round(112 * FAB_SCALE) + 'px!important;min-width:0!important;padding:0!important;border:0!important;border-radius:0!important;background:transparent!important;color:#fff;cursor:grab;display:flex;flex-direction:column;align-items:center;transition:transform .25s;touch-action:none;user-select:none;-webkit-user-select:none;text-align:center;}',
    '#magGisAgent .chat-fab.dragging{cursor:grabbing;transition:none;opacity:.92;}',
    '#magGisAgent .chat-fab.scrolling:not(.dragging){transform:scale(.95);}',
    '#magGisAgent .fab-orb{position:relative;width:' + Math.round(80 * FAB_SCALE) + 'px;height:' + Math.round(80 * FAB_SCALE) + 'px;display:flex;align-items:center;justify-content:center;}',
    '#magGisAgent .ring,#magGisAgent .glow{position:absolute;border-radius:50%;pointer-events:none;}',
    '#magGisAgent .ring.dash{inset:-8px;border:2px dashed rgba(58,242,194,.3);animation:magFabSpin 20s linear infinite;}',
    '#magGisAgent .chat-fab:hover .ring.dash{border-color:rgba(58,242,194,.6);animation-duration:3s;}',
    '#magGisAgent .ring.pulse{inset:0;border:1px solid rgba(58,242,194,.4);animation:magFabPulse 3s ease-in-out infinite;}',
    '#magGisAgent .glow{inset:-4px;background:radial-gradient(circle,rgba(58,242,194,.3) 0%,transparent 70%);animation:magFabGlow 2s ease-in-out infinite;}',
    '#magGisAgent .ring.hover-a,#magGisAgent .ring.hover-b{opacity:0;}',
    '#magGisAgent .ring.hover-a{inset:-4px;border:2px solid rgba(58,242,194,.5);}',
    '#magGisAgent .ring.hover-b{inset:-12px;border:1px solid rgba(58,242,194,.3);}',
    '#magGisAgent .chat-fab:hover .ring.hover-a{animation:magFabHoverA 1s ease-in-out infinite;opacity:1;}',
    '#magGisAgent .chat-fab:hover .ring.hover-b{animation:magFabHoverB 1.5s ease-in-out infinite;opacity:1;}',
    '#magGisAgent .face{position:relative;width:' + Math.round(64 * FAB_SCALE) + 'px;height:' + Math.round(64 * FAB_SCALE) + 'px;border-radius:50%;transition:transform .25s cubic-bezier(.2,.8,.2,1);}',
    '#magGisAgent .chat-fab:hover .face{transform:scale(1.1);}',
    '#magGisAgent .face-bg,#magGisAgent .face-sheen{position:absolute;border-radius:50%;}',
    '#magGisAgent .face-bg{inset:0;background:linear-gradient(135deg,#6b5cff,rgba(107,92,255,.8) 55%,#3af2c2);}',
    '#magGisAgent .face-sheen{inset:4px;background:linear-gradient(135deg,rgba(58,242,194,.2),transparent 70%);}',
    '#magGisAgent .fab-bot{position:absolute;inset:0;margin:auto;width:' + Math.round(36 * FAB_SCALE) + 'px;height:' + Math.round(36 * FAB_SCALE) + 'px;color:#fff;filter:drop-shadow(0 4px 6px rgba(0,0,0,.35));transition:transform .2s;}',
    '#magGisAgent .chat-fab:hover .fab-bot{transform:scale(1.1);}',
    '#magGisAgent .antenna{animation:magFabBlink 1.5s ease-in-out infinite;}',
    '#magGisAgent .eye-l{animation:magFabBlink 1s ease-in-out infinite;}',
    '#magGisAgent .eye-r{animation:magFabBlink 1s ease-in-out .2s infinite;}',
    '#magGisAgent .mouth-bars,#magGisAgent .chat-fab:hover .mouth-idle{display:none;}',
    '#magGisAgent .chat-fab:hover .mouth-bars{display:inline;}',
    '#magGisAgent .bar{transform-box:fill-box;transform-origin:center;animation:magFabEq .35s ease-in-out infinite;}',
    '#magGisAgent .bar:nth-child(2){animation-delay:.05s;}',
    '#magGisAgent .bar:nth-child(3){animation-delay:.1s;}',
    '#magGisAgent .bar:nth-child(4){animation-delay:.15s;}',
    '#magGisAgent .live{position:absolute;top:-3px;right:-3px;width:' + Math.round(16 * FAB_SCALE) + 'px;height:' + Math.round(16 * FAB_SCALE) + 'px;border-radius:50%;background:#3af2c2;border:2px solid #0a0f14;display:flex;align-items:center;justify-content:center;animation:magFabLive 2s ease-in-out infinite;}',
    '#magGisAgent .live i{width:4px;height:4px;border-radius:50%;background:#fff;}',
    '#magGisAgent .fab-copy{width:' + Math.round(96 * FAB_SCALE) + 'px;margin-top:6px;text-align:center;animation:magFabCopyIn .3s ease;}',
    '#magGisAgent .fab-copy b{display:block;font-size:' + Math.round(12 * FAB_SCALE + 1) + 'px;font-weight:600;color:#3af2c2;line-height:1.2;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;}',
    '#magGisAgent .chat-fab:hover .fab-copy b{color:#fff;}',
    '#magGisAgent .fab-copy small{display:block;margin-top:2px;font-family:ui-monospace,monospace;font-size:' + Math.max(8, Math.round(10 * FAB_SCALE)) + 'px;color:rgba(255,255,255,.5);white-space:nowrap;overflow:hidden;text-overflow:ellipsis;}',
    '#magGisAgent .fab-meter{width:' + Math.round(48 * FAB_SCALE) + 'px;height:3px;margin-top:6px;border-radius:999px;background:rgba(255,255,255,.1);overflow:hidden;}',
    '#magGisAgent .fab-meter i{display:block;height:100%;width:0;border-radius:999px;background:#3af2c2;animation:magFabMeter 4s linear;}',
    '#magGisAgent .fab-tip{position:absolute;right:calc(100% + 12px);top:4px;width:180px;padding:10px 12px;border-radius:12px;background:rgba(12,16,24,.95);border:1px solid rgba(58,242,194,.3);box-shadow:0 16px 40px rgba(58,242,194,.16);text-align:left;opacity:0;pointer-events:none;transform:translateX(12px);transition:opacity .25s,transform .25s;}',
    '#magGisAgent .fab-tip::after{content:"";position:absolute;top:22px;right:-5px;width:10px;height:10px;background:rgba(12,16,24,.95);border-right:1px solid rgba(58,242,194,.3);border-top:1px solid rgba(58,242,194,.3);transform:rotate(45deg);}',
    '#magGisAgent .chat-fab:hover:not(.dragging) .fab-tip,#magGisAgent .chat-fab:focus-visible .fab-tip{opacity:1;transform:translateX(0);}',
    '#magGisAgent .fab-tip-status{display:flex;align-items:center;gap:6px;margin-bottom:6px;color:#3af2c2;font-family:ui-monospace,monospace;font-size:10px;letter-spacing:.08em;text-transform:uppercase;}',
    '#magGisAgent .fab-tip-status i{width:7px;height:7px;border-radius:50%;background:#3af2c2;animation:magFabLive 1.5s ease-in-out infinite;}',
    '#magGisAgent .fab-tip b{display:block;margin-bottom:4px;font-size:12px;color:#fff;}',
    '#magGisAgent .fab-tip-body{display:block;font-size:11px;line-height:1.45;color:rgba(255,255,255,.6);}',
    '#magGisAgent .fab-tip-chips{display:flex;gap:6px;margin-top:8px;}',
    '#magGisAgent .fab-tip-chips em{padding:2px 7px;border-radius:999px;font-style:normal;font-size:10px;color:#a78bfa;background:rgba(107,92,255,.2);border:1px solid rgba(107,92,255,.35);}',
    '#magGisAgent .fab-tip-chips em:last-child{color:#3af2c2;background:rgba(58,242,194,.15);border:1px solid rgba(58,242,194,.3);}',

    /* GisMapAskPanel rail — from 8092 data-v-38e3af54 */
    '#magGisAgent .gis-rail{position:fixed;top:16px;right:16px;bottom:16px;width:min(400px,calc(100vw - 32px));z-index:1500;display:flex;flex-direction:column;border-left:3px solid var(--hud-accent);background:var(--hud-panel);box-shadow:var(--hud-glow);}',
    '#magGisAgent .gis-rail[hidden]{display:none!important;}',
    '#magGisAgent .gis-head{display:flex;align-items:center;justify-content:space-between;padding:12px 14px;border-bottom:1px solid var(--hud-border);background:linear-gradient(90deg,rgba(0,212,255,.12),transparent 70%);}',
    '#magGisAgent .gis-title{font-size:13px;font-weight:700;color:var(--hud-text);}',
    '#magGisAgent .gis-sub{margin-top:2px;font-size:10px;font-family:var(--hud-mono);letter-spacing:.6px;text-transform:uppercase;color:var(--hud-muted);}',
    '#magGisAgent .gis-actions{display:flex;gap:6px;}',
    '#magGisAgent .gis-icon{width:28px!important;min-width:28px;height:28px;padding:0!important;border:1px solid var(--hud-border)!important;border-radius:0!important;background:transparent!important;color:var(--hud-muted)!important;cursor:pointer;display:inline-flex;align-items:center;justify-content:center;flex:0 0 auto;text-align:center;}',
    '#magGisAgent .gis-icon:hover{color:var(--hud-accent)!important;border-color:var(--hud-accent)!important;}',
    '#magGisAgent .gis-chips{display:flex;gap:6px;padding:8px 12px;border-bottom:1px solid var(--hud-border);}',
    '#magGisAgent .chip{width:auto!important;flex:0 0 auto;border:1px solid var(--hud-border)!important;border-radius:0!important;background:transparent!important;color:var(--hud-muted)!important;font-size:12px;padding:2px 10px!important;cursor:pointer;text-align:center;}',
    '#magGisAgent .chip.on{border-color:var(--hud-accent)!important;color:var(--hud-accent)!important;background:rgba(0,212,255,.1)!important;}',
    '#magGisAgent .gis-list{flex:1;overflow:auto;padding:12px;display:flex;flex-direction:column;gap:10px;}',
    '#magGisAgent .bubble{max-width:94%;}',
    '#magGisAgent .bubble.user{align-self:flex-end;}',
    '#magGisAgent .bubble.assistant{align-self:flex-start;}',
    '#magGisAgent .bubble-role{font-size:9px;font-family:var(--hud-mono);letter-spacing:.8px;color:var(--hud-muted);margin-bottom:4px;display:flex;gap:6px;align-items:center;}',
    '#magGisAgent .intent-tag{border:1px solid var(--hud-border);padding:0 4px;font-size:9px;color:var(--hud-accent);}',
    '#magGisAgent .bubble-body{padding:8px 10px;font-size:13px;line-height:1.5;white-space:pre-wrap;word-break:break-word;color:var(--hud-text);border:1px solid var(--hud-border);background:var(--hud-panel2);}',
    '#magGisAgent .bubble.user .bubble-body{border-color:var(--hud-accent);background:rgba(0,212,255,.1);}',
    '#magGisAgent .bubble-body.muted{color:var(--hud-muted);}',
    '#magGisAgent .exec-bar{margin-top:4px;font-size:11px;color:var(--hud-accent);}',
    '#magGisAgent .cite-box{margin-top:6px;display:flex;flex-direction:column;gap:4px;}',
    '#magGisAgent .cite{font-size:11px;color:var(--hud-accent);text-decoration:none;}',
    '#magGisAgent .cite:hover{text-decoration:underline;}',
    /* 覆盖业务控制台全局 input/button{width:100%;border-radius:8px}，对齐 GIS 直角输入区 */
    '#magGisAgent .gis-foot{display:flex;gap:8px;padding:10px 12px;border-top:1px solid var(--hud-border);align-items:flex-end;}',
    '#magGisAgent .gis-input{flex:1 1 auto!important;min-width:0!important;width:auto!important;max-width:none!important;height:auto!important;min-height:52px;resize:none;padding:8px 10px!important;border:1px solid var(--hud-border)!important;border-radius:0!important;background:var(--hud-panel2)!important;color:var(--hud-text)!important;font-size:13px!important;font-family:inherit;outline:none;line-height:1.45;appearance:none;-webkit-appearance:none;}',
    '#magGisAgent .gis-input:focus{border-color:var(--hud-accent)!important;}',
    '#magGisAgent .gis-input::placeholder{color:var(--hud-muted);opacity:1;}',
    '#magGisAgent .gis-send{flex:0 0 auto!important;width:auto!important;min-width:56px;height:36px!important;padding:0 14px!important;border:1px solid var(--hud-accent)!important;border-radius:0!important;background:rgba(0,212,255,.12)!important;color:var(--hud-accent)!important;font-size:12px!important;cursor:pointer;text-align:center;white-space:nowrap;appearance:none;-webkit-appearance:none;}',
    '#magGisAgent .gis-send:disabled{opacity:.45;cursor:not-allowed;}',

    '@keyframes magFabSpin{to{transform:rotate(360deg);}}',
    '@keyframes magFabPulse{0%,100%{transform:scale(1);opacity:.5;}50%{transform:scale(1.5);opacity:0;}}',
    '@keyframes magFabGlow{0%,100%{opacity:.5;transform:scale(1);}50%{opacity:.8;transform:scale(1.1);}}',
    '@keyframes magFabHoverA{0%,100%{transform:scale(1);opacity:.5;}50%{transform:scale(1.3);opacity:0;}}',
    '@keyframes magFabHoverB{0%,100%{transform:scale(1);opacity:.3;}50%{transform:scale(1.4);opacity:0;}}',
    '@keyframes magFabBlink{0%,100%{opacity:1;}50%{opacity:.45;}}',
    '@keyframes magFabLive{0%,100%{transform:scale(1);}50%{transform:scale(1.12);}}',
    '@keyframes magFabEq{0%,100%{transform:scaleY(.55);}50%{transform:scaleY(1.15);}}',
    '@keyframes magFabCopyIn{from{opacity:0;transform:translateY(8px);}to{opacity:1;transform:none;}}',
    '@keyframes magFabMeter{from{width:0;}to{width:100%;}}',
    '@media (prefers-reduced-motion:reduce){',
    '  #magGisAgent .ring,#magGisAgent .glow,#magGisAgent .live,#magGisAgent .antenna,#magGisAgent .eye,#magGisAgent .bar,#magGisAgent .fab-meter i,#magGisAgent .fab-tip-status i{animation:none;}',
    '}'
  ].join('');

  document.head.appendChild(style);
  document.body.appendChild(root);

  const fab = root.querySelector('#magAgentFab');
  const rail = root.querySelector('#magAgentRail');
  const list = root.querySelector('#magAgentList');
  const input = root.querySelector('#magAgentInput');
  const sendBtn = root.querySelector('#magAgentSend');
  const fabCopy = root.querySelector('#magFabCopy');
  const fabMeter = root.querySelector('#magFabMeter');

  let forceMode = '';
  let sending = false;
  let conversationId = sessionStorage.getItem(CONV_KEY) || '';
  let phraseIdx = 0;
  let scrollTimer = 0;
  let fabDragMoved = false;

  function stop(ev) {
    ev.stopPropagation();
  }
  ['pointerdown', 'mousedown', 'mouseup', 'click', 'dblclick', 'wheel', 'keydown'].forEach((type) => {
    root.addEventListener(type, stop);
  });

  function clamp(n, min, max) {
    return Math.max(min, Math.min(max, n));
  }

  function saveFabPos(left, top) {
    try {
      localStorage.setItem(FAB_POS_KEY, JSON.stringify({ left: Math.round(left), top: Math.round(top) }));
    } catch (_) {}
  }

  function applyFabPos(left, top) {
    const rect = fab.getBoundingClientRect();
    const maxL = Math.max(0, window.innerWidth - rect.width);
    const maxT = Math.max(0, window.innerHeight - rect.height);
    const l = clamp(left, 0, maxL);
    const t = clamp(top, 0, maxT);
    fab.style.left = l + 'px';
    fab.style.top = t + 'px';
    fab.style.right = 'auto';
    fab.style.bottom = 'auto';
    return { left: l, top: t };
  }

  function restoreFabPos() {
    try {
      const raw = localStorage.getItem(FAB_POS_KEY);
      if (!raw) return;
      const pos = JSON.parse(raw);
      if (pos && Number.isFinite(pos.left) && Number.isFinite(pos.top)) {
        applyFabPos(pos.left, pos.top);
      }
    } catch (_) {}
  }

  function bindFabDrag() {
    let active = false;
    let dragging = false;
    let startX = 0;
    let startY = 0;
    let originL = 0;
    let originT = 0;
    const THRESHOLD = 6;

    fab.addEventListener('pointerdown', (e) => {
      if (e.button != null && e.button !== 0) return;
      const rect = fab.getBoundingClientRect();
      active = true;
      dragging = false;
      fabDragMoved = false;
      startX = e.clientX;
      startY = e.clientY;
      originL = rect.left;
      originT = rect.top;
      try {
        fab.setPointerCapture(e.pointerId);
      } catch (_) {}
    });

    fab.addEventListener('pointermove', (e) => {
      if (!active) return;
      const dx = e.clientX - startX;
      const dy = e.clientY - startY;
      if (!dragging && Math.hypot(dx, dy) < THRESHOLD) return;
      if (!dragging) {
        dragging = true;
        fabDragMoved = true;
        fab.classList.add('dragging');
      }
      e.preventDefault();
      applyFabPos(originL + dx, originT + dy);
    });

    function endDrag(e) {
      if (!active) return;
      active = false;
      if (dragging) {
        const rect = fab.getBoundingClientRect();
        const saved = applyFabPos(rect.left, rect.top);
        saveFabPos(saved.left, saved.top);
      }
      dragging = false;
      fab.classList.remove('dragging');
      try {
        if (e && e.pointerId != null) fab.releasePointerCapture(e.pointerId);
      } catch (_) {}
    }

    fab.addEventListener('pointerup', endDrag);
    fab.addEventListener('pointercancel', endDrag);
  }

  function toast(msg) {
    if (typeof window.showToast === 'function') window.showToast(msg);
  }

  function syncSendEnabled() {
    sendBtn.disabled = sending || !input.value.trim();
  }

  function renderPhrase() {
    const p = PHRASES[phraseIdx % PHRASES.length];
    fabCopy.querySelector('b').textContent = p.text;
    fabCopy.querySelector('small').textContent = p.sub;
    const meter = fabMeter.cloneNode(false);
    meter.id = 'magFabMeter';
    fabMeter.replaceWith(meter);
  }

  function addBubble(msg) {
    const el = document.createElement('div');
    el.className = 'bubble ' + (msg.role || 'assistant');

    const role = document.createElement('div');
    role.className = 'bubble-role';
    role.appendChild(document.createTextNode(msg.role === 'user' ? 'YOU' : '智航'));
    if (msg.intent) {
      const tag = document.createElement('span');
      tag.className = 'intent-tag';
      tag.textContent = msg.intent;
      role.appendChild(tag);
    }
    el.appendChild(role);

    const body = document.createElement('div');
    body.className = 'bubble-body' + (msg.muted ? ' muted' : '');
    body.textContent = msg.content || '';
    el.appendChild(body);

    if (msg.executed && msg.executed.length) {
      const exec = document.createElement('div');
      exec.className = 'exec-bar';
      exec.textContent = '已执行：' + msg.executed.join(' · ');
      el.appendChild(exec);
    }

    if (msg.citations && msg.citations.length) {
      const box = document.createElement('div');
      box.className = 'cite-box';
      msg.citations.slice(0, 3).forEach((c) => {
        const a = document.createElement('a');
        a.className = 'cite';
        a.href = c.link || 'http://127.0.0.1:8092/pp/knowledge';
        a.target = '_blank';
        a.rel = 'noopener';
        a.textContent = c.title || '知识条目';
        box.appendChild(a);
      });
      el.appendChild(box);
    }

    list.appendChild(el);
    list.scrollTop = list.scrollHeight;
    return el;
  }

  function setOpen(on) {
    rail.hidden = !on;
    fab.hidden = !!on;
    if (on) {
      input.focus();
      list.scrollTop = list.scrollHeight;
    }
  }

  function applySceneCommands(cmds) {
    const send = window.sendAction;
    const executed = [];
    (cmds || []).forEach((cmd) => {
      const op = String(cmd.command || cmd.op || '').toUpperCase();
      const payload = cmd.payload && typeof cmd.payload === 'object' ? cmd.payload : {};
      const sn = payload.sn || cmd.sn || payload.deviceId || cmd.deviceId;
      if ((op === 'LOCATE_DEVICE' || op === 'SELECT_TWIN' || op === 'SET_TWIN_POSE' || op === 'FLY_TO_DEVICE') && sn != null && sn !== '') {
        const targetId = String(sn);
        if (typeof send === 'function') {
          send('VIEW_CONTROL', { viewType: 'FLY_TO', targetId: targetId });
          send('MODEL_HIGHLIGHT', { targetId: targetId, highlightType: 'ON', shaderEffect: 'EMISSIVE', color: '#00E5FF' });
        }
        executed.push('定位 ' + targetId);
        return;
      }
      if (op === 'CLEAR_SELECTION' || op === 'CLEAR_FOCUS') {
        if (typeof send === 'function') send('MODEL_HIGHLIGHT', { highlightType: 'CLEAR' });
        executed.push('清除选中');
        return;
      }
      if (op === 'LOCATE_MISSION') {
        executed.push('任务 ' + (payload.missionId || cmd.id || ''));
        return;
      }
      if (op === 'SET_MAP_VIEW' || op === 'SWITCH_BASEMAP' || op === 'SET_MAP_LAYER' || op === 'SWITCH_VIEW') {
        executed.push(op);
        return;
      }
      if (op) executed.push(op);
    });
    if (executed.length) toast(executed.join(' · '));
    return executed;
  }

  async function send() {
    const q = input.value.trim();
    if (!q || sending) return;
    input.value = '';
    syncSendEnabled();
    addBubble({ role: 'user', content: q });
    sending = true;
    syncSendEnabled();
    const thinking = addBubble({ role: 'assistant', content: '思考中…', muted: true });
    try {
      const res = await fetch(PROXY, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json', Accept: 'application/json' },
        body: JSON.stringify({
          question: q,
          conversationId: conversationId || undefined,
          forceMode: forceMode || undefined,
          mapContext: { view: 'pixel-streaming', projectId: 1 }
        })
      });
      const body = await res.json();
      if (!res.ok || (body && typeof body.code === 'number' && body.code !== 200)) {
        throw new Error((body && (body.msg || body.message)) || 'HTTP ' + res.status);
      }
      const data = (body && body.data) || body || {};
      if (data.conversationId) {
        conversationId = data.conversationId;
        sessionStorage.setItem(CONV_KEY, conversationId);
      }
      const executed = applySceneCommands(data.sceneCommands || []);
      thinking.remove();
      addBubble({
        role: 'assistant',
        content: (data.answer || '').trim() || '（空回复）',
        intent: data.intent,
        executed: executed,
        citations: data.citations
      });
    } catch (err) {
      thinking.remove();
      addBubble({ role: 'assistant', content: err && err.message ? err.message : '智航请求失败' });
    } finally {
      sending = false;
      syncSendEnabled();
    }
  }

  fab.addEventListener('click', (e) => {
    if (fabDragMoved) {
      e.preventDefault();
      e.stopPropagation();
      fabDragMoved = false;
      return;
    }
    setOpen(true);
  });
  bindFabDrag();
  restoreFabPos();
  window.addEventListener('resize', () => {
    if (!fab.style.left) return;
    applyFabPos(parseFloat(fab.style.left) || 0, parseFloat(fab.style.top) || 0);
  });
  sendBtn.addEventListener('click', send);
  input.addEventListener('input', syncSendEnabled);
  input.addEventListener('keydown', (e) => {
    if (e.key === 'Enter' && !e.shiftKey) {
      e.preventDefault();
      send();
    }
  });
  root.querySelector('[data-act="close"]').addEventListener('click', () => setOpen(false));
  root.querySelector('[data-act="reset"]').addEventListener('click', () => {
    conversationId = '';
    sessionStorage.removeItem(CONV_KEY);
    list.innerHTML = '';
    addBubble({ role: 'assistant', content: '已新开会话。继续提问即可。' });
  });
  root.querySelectorAll('.gis-chips .chip').forEach((btn) => {
    btn.addEventListener('click', () => {
      const mode = btn.getAttribute('data-mode') || '';
      forceMode = forceMode === mode ? '' : mode;
      root.querySelectorAll('.gis-chips .chip').forEach((b) => {
        b.classList.toggle('on', b.getAttribute('data-mode') === forceMode);
      });
    });
  });

  window.addEventListener(
    'scroll',
    () => {
      fab.classList.add('scrolling');
      window.clearTimeout(scrollTimer);
      scrollTimer = window.setTimeout(() => fab.classList.remove('scrolling'), 300);
    },
    { passive: true }
  );

  window.openMagAgent = function () {
    setOpen(true);
  };

  renderPhrase();
  window.setInterval(() => {
    phraseIdx = (phraseIdx + 1) % PHRASES.length;
    renderPhrase();
  }, 4000);

  addBubble({
    role: 'assistant',
    content: '地磁智航 · GIS 助手在线。可问知识、查设备/任务，或说「聚焦某终端」「飞到设备」驱动孪生场景。'
  });
  syncSendEnabled();
})();
