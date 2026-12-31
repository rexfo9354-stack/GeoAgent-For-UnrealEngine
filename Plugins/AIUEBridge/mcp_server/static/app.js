const state = {
  sessionId: localStorage.getItem("aiue_session_id") || null,
  sending: false,
  modelSelectBusy: false,
  modelDeleteBusy: false,
  ollamaPullBusy: false,
  shellBusy: false,
  shellEnabled: true,
  activeModel: "",
  lastOllamaSnapshot: null,
  rightSidebarVisible: true,
  rightSidebarExpanded: false,
  toolLogExpanded: false,
  toolLogDismissed: false,
};

const RIGHT_SIDEBAR_DOUBLE_MIDDLE_MS = 450;
const PULL_STATES_KEY = "aiue_pull_states";
const SHELL_OUTPUT_KEY = "aiue_shell_output";

const $ = (sel) => document.querySelector(sel);
const $$ = (sel) => document.querySelectorAll(sel);

function ollamaLibraryUrl(modelName) {
  const base = (modelName || "").split(":")[0];
  return `https://ollama.com/library/${encodeURIComponent(base)}`;
}

function setStatus(id, ok, text) {
  const el = $(id);
  el.classList.toggle("ok", ok);
  el.classList.toggle("err", !ok);
  el.querySelector(".value").textContent = text;
}

async function fetchJSON(url, options = {}) {
  const resp = await fetch(url, {
    headers: { "Content-Type": "application/json" },
    ...options,
  });
  const data = await resp.json().catch(() => ({}));
  if (!resp.ok) {
    const detail = data.detail || resp.statusText;
    if (resp.status === 404 && url.includes("/api/shell")) {
      throw new Error("Shell API 不存在 — 请重启 web_app.py 后 Ctrl+F5 刷新");
    }
    if (resp.status === 404 && url.includes("/api/ollama/delete")) {
      throw new Error("Delete API 不存在 — 请重启 web_app.py 后 Ctrl+F5 刷新");
    }
    if (resp.status === 404 && url.includes("/api/ollama/unload")) {
      throw new Error("Unload API 不存在 — 请重启 web_app.py 后 Ctrl+F5 刷新");
    }
    if (resp.status === 404 && url.includes("/api/tool/execute")) {
      throw new Error("Tool API 不存在 — 请重启 web_app.py 后 Ctrl+F5 刷新");
    }
    if (resp.status === 404 && url.includes("/api/project/")) {
      const detailStr = String(data.detail || "");
      if (detailStr.includes("尚未打开")) {
        throw new Error("项目未加载 — 请点击「打开」或重新输入项目路径");
      }
      throw new Error("项目浏览器 API 不存在 — 请重启 web_app.py 后 Ctrl+F5 刷新");
    }
    throw new Error(typeof detail === "string" ? detail : JSON.stringify(detail));
  }
  return data;
}

/* ── Right sidebar layout (中键) ── */
function applyRightSidebarLayout() {
  const app = $(".app");
  if (!app) return;
  app.classList.toggle("right-sidebar-hidden", !state.rightSidebarVisible);
  app.classList.toggle(
    "right-sidebar-expanded",
    state.rightSidebarVisible && state.rightSidebarExpanded
  );
}

function toggleRightSidebarExpand() {
  if (!state.rightSidebarVisible) return;
  state.rightSidebarExpanded = !state.rightSidebarExpanded;
  applyRightSidebarLayout();
}

function toggleRightSidebarVisibility() {
  state.rightSidebarVisible = !state.rightSidebarVisible;
  if (state.rightSidebarVisible) {
    state.rightSidebarExpanded = false;
  }
  applyRightSidebarLayout();
}

function preventMiddleMouseDefault(el) {
  el.addEventListener("mousedown", (e) => {
    if (e.button === 1) e.preventDefault();
  });
  el.addEventListener("auxclick", (e) => {
    if (e.button === 1) e.preventDefault();
  });
}

function initRightSidebarMouseControls() {
  const sidebarRight = $(".sidebar-right");
  const chatArea = $(".chat-area");
  if (!sidebarRight || !chatArea) return;

  chatArea.classList.add("middle-toggle-zone");
  preventMiddleMouseDefault(sidebarRight);
  preventMiddleMouseDefault(chatArea);

  sidebarRight.addEventListener("auxclick", (e) => {
    if (e.button !== 1) return;
    e.preventDefault();
    toggleRightSidebarExpand();
  });

  let chatMiddleClickTimes = [];
  chatArea.addEventListener("auxclick", (e) => {
    if (e.button !== 1) return;
    if (e.target.closest("textarea, button, a, input, select, .tool-log")) return;
    e.preventDefault();

    const now = Date.now();
    chatMiddleClickTimes = chatMiddleClickTimes.filter((t) => now - t < RIGHT_SIDEBAR_DOUBLE_MIDDLE_MS);
    chatMiddleClickTimes.push(now);

    if (chatMiddleClickTimes.length >= 2) {
      chatMiddleClickTimes = [];
      toggleRightSidebarVisibility();
    }
  });

  applyRightSidebarLayout();
}

/* ── Tool log layout (中键) ── */
function applyToolLogLayout() {
  const chatArea = $(".chat-area");
  const toolLog = $("#tool-log");
  if (!chatArea || !toolLog) return;
  chatArea.classList.toggle("tool-log-expanded", state.toolLogExpanded && !toolLog.hidden);
  toolLog.classList.toggle("tool-log-expanded", state.toolLogExpanded && !toolLog.hidden);
}

function toggleToolLogExpand() {
  const toolLog = $("#tool-log");
  if (!toolLog || toolLog.hidden) return;
  state.toolLogExpanded = !state.toolLogExpanded;
  applyToolLogLayout();
}

function initToolLogMouseControls() {
  const toolLog = $("#tool-log");
  if (!toolLog) return;

  preventMiddleMouseDefault(toolLog);

  toolLog.addEventListener("auxclick", (e) => {
    if (e.button !== 1) return;
    if (e.target.closest("#btn-close-log")) return;
    e.preventDefault();
    e.stopPropagation();
    toggleToolLogExpand();
  });
}

/* ── Tabs ── */
function initTabs() {
  $$(".tab-bar").forEach((bar) => {
    const scope = bar.dataset.tabScope || "model";
    bar.querySelectorAll(".tab").forEach((tab) => {
      tab.addEventListener("click", () => {
        const name = tab.dataset.tab;
        bar.querySelectorAll(".tab").forEach((t) => t.classList.toggle("active", t === tab));

        if (scope === "main") {
          const panels = {
            project: $("#right-panel-project"),
            models: $("#right-panel-models"),
            shell: $("#right-panel-shell"),
          };
          for (const [key, panel] of Object.entries(panels)) {
            const show = key === name;
            panel?.classList.toggle("active", show);
            if (panel) panel.hidden = !show;
          }
          return;
        }

        if (scope === "model") {
          const root = $("#right-panel-models");
          root?.querySelectorAll(".tab-panel").forEach((panel) => {
            const show = panel.id === `tab-${name}`;
            panel.classList.toggle("active", show);
            panel.hidden = !show;
          });
        }
      });
    });
  });
}

function switchMainTab(name) {
  const tab = $(`.tab-bar[data-tab-scope="main"] .tab[data-tab="${name}"]`);
  if (tab) tab.click();
}

function switchModelTab(name) {
  switchMainTab("models");
  const tab = $(`.tab-bar[data-tab-scope="model"] .tab[data-tab="${name}"]`);
  if (tab) tab.click();
}

/* ── Ollama 模型 ── */
const MODEL_PLAY_SVG =
  '<svg viewBox="0 0 24 24" width="16" height="16" fill="currentColor">' +
  '<path d="M8 5v14l11-7z"/></svg>';
const MODEL_STOP_SVG =
  '<svg viewBox="0 0 24 24" width="16" height="16" fill="currentColor">' +
  '<rect x="6" y="6" width="12" height="12" rx="1.5"/></svg>';

function setModelActionButtonsDisabled(disabled) {
  $$(".model-load-btn, .model-stop-btn").forEach((btn) => {
    btn.disabled = disabled;
  });
}

function updateModelHint(ollama) {
  const hint = $("#model-hint");
  if (!hint) return;
  if (!ollama?.ok) {
    hint.textContent = "Ollama 未连接";
    return;
  }
  const running = ollama.running_models || [];
  if (ollama.pinned) {
    hint.textContent = running.length ? `锁定 · 运行: ${running.join(", ")}` : "已锁定";
    return;
  }
  if (running.length) {
    hint.textContent = `跟随: ${running.join(", ")}`;
    return;
  }
  hint.textContent = `默认 ${ollama.configured_model || "-"}`;
}

function applyOllamaModels(ollama) {
  if (ollama?.ok) {
    state.activeModel = ollama.active_model || "";
    state.lastOllamaSnapshot = { ...ollama };
  }
  renderCurrentModels(ollama);
  renderInstalledModels(ollama);
}

function patchCurrentModelRows(runningModels, activeModel) {
  const snap = state.lastOllamaSnapshot;
  if (!snap?.ok) return;
  renderCurrentModels({
    ...snap,
    running_models: runningModels,
    active_model: activeModel ?? snap.active_model,
  });
}

async function unloadRunningModelsExcept(keepModel) {
  const data = await fetchJSON("/api/status");
  const running = data.ollama?.running_models || [];
  for (const name of running) {
    if (name !== keepModel) {
      await fetchJSON("/api/ollama/unload", {
        method: "POST",
        body: JSON.stringify({ model: name }),
      });
    }
  }
}

function renderCurrentModels(ollama) {
  const list = $("#current-model-list");
  if (!list) return;
  list.innerHTML = "";

  if (!ollama?.ok) {
    list.innerHTML = '<li class="empty-hint">Ollama 未连接</li>';
    updateModelHint(ollama);
    return;
  }

  const models = ollama.models || [];
  const running = new Set(ollama.running_models || []);

  if (!models.length) {
    list.innerHTML = '<li class="empty-hint">暂无可用模型</li>';
    updateModelHint(ollama);
    return;
  }

  for (const name of models) {
    const li = document.createElement("li");
    const isRunning = running.has(name);
    li.className = "model-card model-card-current" + (isRunning ? " active" : "");

    const main = document.createElement("div");
    main.className = "model-card-main";
    const nameEl = document.createElement("span");
    nameEl.className = "model-name";
    nameEl.textContent = name;
    nameEl.title = name;
    main.appendChild(nameEl);

    const runWrap = document.createElement("div");
    runWrap.className = "model-card-run";

    const actionBtn = document.createElement("button");
    actionBtn.type = "button";
    actionBtn.disabled = state.modelSelectBusy;

    if (isRunning) {
      actionBtn.className = "model-stop-btn";
      actionBtn.title = `停止模型 ${name}`;
      actionBtn.setAttribute("aria-label", `停止 ${name}`);
      actionBtn.innerHTML = `<span class="load-icon" aria-hidden="true">${MODEL_STOP_SVG}</span>`;
      actionBtn.addEventListener("click", () => stopModelByName(name));
    } else {
      actionBtn.className = "model-load-btn";
      actionBtn.title = `运行模型 ${name}`;
      actionBtn.setAttribute("aria-label", `运行 ${name}`);
      actionBtn.innerHTML = `<span class="load-icon" aria-hidden="true">${MODEL_PLAY_SVG}</span>`;
      actionBtn.addEventListener("click", () => loadModelByName(name));
    }

    const runLabel = document.createElement("span");
    runLabel.className = "model-run-label";
    runLabel.textContent = isRunning ? "运行中" : "使用模型";
    runLabel.classList.toggle("is-running", isRunning);

    runWrap.appendChild(runLabel);
    runWrap.appendChild(actionBtn);

    li.appendChild(main);
    li.appendChild(runWrap);
    list.appendChild(li);
  }

  updateModelHint(ollama);
}

function renderInstalledModels(ollama) {
  const list = $("#installed-model-links");
  if (!list) return;
  list.innerHTML = "";

  if (!ollama?.ok) {
    list.innerHTML = '<li class="empty-hint">Ollama 未连接</li>';
    return;
  }

  const models = ollama.models || [];
  if (!models.length) {
    list.innerHTML =
      '<li class="empty-hint">暂无模型 · <a href="https://ollama.com/library" target="_blank" rel="noopener">去 Library ↗</a></li>';
    return;
  }

  const running = new Set(ollama.running_models || []);
  const active = ollama.active_model || "";

  for (const name of models) {
    const li = document.createElement("li");
    li.className = "model-card" + (name === active ? " active" : "");

    const main = document.createElement("div");
    main.className = "model-card-main";
    const nameEl = document.createElement("span");
    nameEl.className = "model-name";
    nameEl.textContent = name;
    nameEl.title = name;
    main.appendChild(nameEl);
    if (running.has(name)) {
      const tag = document.createElement("span");
      tag.className = "tag-running";
      tag.textContent = "运行中";
      main.appendChild(tag);
    }

    const actions = document.createElement("div");
    actions.className = "model-card-actions";

    const loadBtn = document.createElement("button");
    loadBtn.type = "button";
    loadBtn.className = "btn-xs primary-xs";
    loadBtn.textContent = "加载";
    loadBtn.title = `ollama run ${name}`;
    loadBtn.addEventListener("click", () => loadModelByName(name));

    const linkBtn = document.createElement("a");
    linkBtn.className = "btn-xs";
    linkBtn.href = ollamaLibraryUrl(name);
    linkBtn.target = "_blank";
    linkBtn.rel = "noopener noreferrer";
    linkBtn.textContent = "↗";
    linkBtn.title = "Ollama Library";

    const delBtn = document.createElement("button");
    delBtn.type = "button";
    delBtn.className = "btn-xs danger-xs";
    delBtn.textContent = "删除";
    delBtn.title = `ollama rm ${name}`;
    delBtn.addEventListener("click", () => deleteModelByName(name));

    actions.appendChild(loadBtn);
    actions.appendChild(delBtn);
    actions.appendChild(linkBtn);
    li.appendChild(main);
    li.appendChild(actions);
    list.appendChild(li);
  }
}

const DEFAULT_PULL_TAGS = {
  "qwen2.5": "qwen2.5:7b",
  "llama3.1": "llama3.1:8b",
  "mistral": "mistral:latest",
  "deepseek-r1": "deepseek-r1:latest",
  "codellama": "codellama:latest",
  "gemma2": "gemma2:latest",
  "phi3": "phi3:latest",
  "llava": "llava:latest",
};

function resolvePullTag(item) {
  if (item?.pull_tag) return item.pull_tag;
  if (item?.name && DEFAULT_PULL_TAGS[item.name]) return DEFAULT_PULL_TAGS[item.name];
  return item?.name ? `${item.name}:latest` : "";
}

function getPullStates() {
  try {
    return JSON.parse(localStorage.getItem(PULL_STATES_KEY) || "{}");
  } catch {
    return {};
  }
}

function sanitizePullStates() {
  const all = getPullStates();
  let changed = false;
  for (const [tag, saved] of Object.entries(all)) {
    if (saved?.status === "pulling") {
      delete all[tag];
      changed = true;
    }
  }
  if (changed) localStorage.setItem(PULL_STATES_KEY, JSON.stringify(all));
}

function persistPullState(tag, patch) {
  if (!tag) return;
  const all = getPullStates();
  all[tag] = { ...(all[tag] || {}), ...patch, updatedAt: Date.now() };
  localStorage.setItem(PULL_STATES_KEY, JSON.stringify(all));
}

function clearPullState(tag) {
  if (!tag) return;
  const all = getPullStates();
  if (!all[tag]) return;
  delete all[tag];
  localStorage.setItem(PULL_STATES_KEY, JSON.stringify(all));
}

function persistShellOutput(text, tone) {
  localStorage.setItem(
    SHELL_OUTPUT_KEY,
    JSON.stringify({ text, tone: tone || null, updatedAt: Date.now() })
  );
}

function restoreShellOutput() {
  const output = $("#shell-output");
  if (!output) return;
  try {
    const saved = JSON.parse(localStorage.getItem(SHELL_OUTPUT_KEY) || "null");
    if (!saved?.text) return;
    output.textContent = saved.text;
    output.classList.remove("ok", "err");
    if (saved.tone === "ok") output.classList.add("ok");
    if (saved.tone === "err") output.classList.add("err");
  } catch (_) {}
}

function createTilePullUi(tile, pullBtn, pullTag, delBtn) {
  const status = document.createElement("div");
  status.className = "tile-pull-status";
  status.hidden = true;
  status.innerHTML =
    '<div class="tile-pull-track"><div class="tile-pull-fill"></div></div>' +
    '<span class="tile-pull-label">准备中…</span>';

  const fill = status.querySelector(".tile-pull-fill");
  const label = status.querySelector(".tile-pull-label");
  tile.appendChild(status);

  const toggleDeleteBtn = (show) => {
    if (delBtn) delBtn.hidden = !show;
  };

  const applyVisual = (kind, pct, text, disablePull) => {
    status.hidden = false;
    tile.classList.remove("tile-pulling", "tile-pull-ok", "tile-pull-err");
    if (kind === "pulling") tile.classList.add("tile-pulling");
    if (kind === "success") tile.classList.add("tile-pull-ok");
    if (kind === "error") tile.classList.add("tile-pull-err");
    if (pct != null) fill.style.width = `${pct}%`;
    label.textContent = text;
    pullBtn.disabled = !!disablePull;
    toggleDeleteBtn(kind === "success");
  };

  return {
    start() {
      toggleDeleteBtn(false);
      applyVisual("pulling", 0, "准备中…", true);
      persistPullState(pullTag, { status: "pulling", label: "准备中…", pct: 0 });
    },
    setProgress(pct, text) {
      toggleDeleteBtn(false);
      applyVisual("pulling", pct ?? null, text, true);
      persistPullState(pullTag, { status: "pulling", label: text, pct: pct ?? null });
    },
    setSuccess() {
      applyVisual("success", 100, "✓ 成功", false);
      persistPullState(pullTag, { status: "success", label: "✓ 成功", pct: 100 });
    },
    setError(message) {
      toggleDeleteBtn(false);
      const text = `✗ 失败 · ${message}`;
      applyVisual("error", 0, text, false);
      persistPullState(pullTag, { status: "error", label: text, pct: 0 });
    },
    reset() {
      status.hidden = true;
      toggleDeleteBtn(false);
      tile.classList.remove("tile-pulling", "tile-pull-ok", "tile-pull-err");
      fill.style.width = "0%";
      label.textContent = "准备中…";
      pullBtn.disabled = false;
      clearPullState(pullTag);
    },
    restore(saved) {
      if (!saved?.status || saved.status === "pulling") return;
      if (saved.status === "success") {
        applyVisual("success", saved.pct ?? 100, saved.label || "✓ 成功", false);
        return;
      }
      if (saved.status === "error") {
        applyVisual("error", 0, saved.label || "✗ 失败", false);
      }
    },
  };
}

function parsePullProgress(data) {
  if (data.error) return { error: String(data.error) };
  if (data.status === "success") return { success: true };
  if (data.status === "pulling manifest") return { label: "获取 manifest…" };
  if (data.total != null && data.completed != null) {
    const pct = Math.min(100, Math.round((data.completed / data.total) * 100));
    return {
      pct,
      label: `${pct}% · ${formatBytes(data.completed)} / ${formatBytes(data.total)}`,
    };
  }
  if (data.status) return { label: data.status };
  return null;
}

async function loadOllamaLibraryLinks() {
  const grid = $("#popular-model-links");
  if (!grid) return;
  try {
    const data = await fetchJSON("/api/ollama/library");
    grid.innerHTML = "";
    for (const item of data.popular || []) {
      const tile = document.createElement("div");
      tile.className = "model-tile";

      const head = document.createElement("div");
      head.className = "tile-head";
      const a = document.createElement("a");
      a.href = item.url;
      a.target = "_blank";
      a.rel = "noopener noreferrer";
      a.textContent = item.label;
      a.title = item.url;
      const desc = document.createElement("span");
      desc.className = "tile-desc";
      desc.textContent = item.desc;
      head.appendChild(a);
      head.appendChild(desc);

      const actions = document.createElement("div");
      actions.className = "tile-actions";

      const pullTag = resolvePullTag(item);
      const pullBtn = document.createElement("button");
      pullBtn.type = "button";
      pullBtn.className = "btn-xs";
      pullBtn.textContent = "pull";
      pullBtn.title = `ollama pull ${pullTag}`;

      const delBtn = document.createElement("button");
      delBtn.type = "button";
      delBtn.className = "btn-xs danger-xs tile-del-btn";
      delBtn.textContent = "删除";
      delBtn.hidden = true;
      delBtn.title = `ollama rm ${pullTag}`;

      const tileUi = createTilePullUi(tile, pullBtn, pullTag, delBtn);
      const savedPull = getPullStates()[pullTag];
      if (savedPull) tileUi.restore(savedPull);

      pullBtn.addEventListener("click", () => runOllamaPull(pullTag, tileUi));
      delBtn.addEventListener("click", async () => {
        if (await deleteModelByName(pullTag)) tileUi.reset();
      });

      const infoBtn = document.createElement("a");
      infoBtn.className = "btn-xs";
      infoBtn.href = item.url;
      infoBtn.target = "_blank";
      infoBtn.rel = "noopener noreferrer";
      infoBtn.textContent = "↗";

      actions.appendChild(pullBtn);
      actions.appendChild(delBtn);
      actions.appendChild(infoBtn);
      tile.appendChild(head);
      tile.appendChild(actions);
      grid.appendChild(tile);
    }
  } catch (_) {
    grid.innerHTML =
      '<div class="empty-hint" style="grid-column:1/-1"><a href="https://ollama.com/library" target="_blank" rel="noopener">打开 Ollama Library ↗</a></div>';
  }
}

async function loadModelByName(model) {
  if (!model || state.modelSelectBusy) return;

  state.modelSelectBusy = true;
  setModelActionButtonsDisabled(true);
  const hint = $("#model-hint");
  const prevHint = hint?.textContent || "";
  if (hint) hint.textContent = `加载 ${model}…`;

  try {
    // 先停掉其它运行中的模型（截图2），再加载目标模型（截图3）
    await unloadRunningModelsExcept(model);
    patchCurrentModelRows([model], model);

    const data = await fetchJSON("/api/ollama/model", {
      method: "POST",
      body: JSON.stringify({ model }),
    });
    state.sessionId = null;
    localStorage.removeItem("aiue_session_id");
    $("#session-label").textContent = "";
    if (data.message) appendMessage("assistant", data.message);
    await refreshStatus();
  } catch (e) {
    if (hint) hint.textContent = prevHint;
    appendMessage("assistant", `切换模型失败: ${e.message}`);
    await refreshStatus();
  } finally {
    state.modelSelectBusy = false;
    setModelActionButtonsDisabled(false);
  }
}

async function stopModelByName(model) {
  if (!model || state.modelSelectBusy) return;

  state.modelSelectBusy = true;
  setModelActionButtonsDisabled(true);
  const hint = $("#model-hint");
  const prevHint = hint?.textContent || "";
  if (hint) hint.textContent = `停止 ${model}…`;

  try {
    const running = state.lastOllamaSnapshot?.running_models || [];
    patchCurrentModelRows(
      running.filter((name) => name !== model),
      state.lastOllamaSnapshot?.active_model
    );

    await fetchJSON("/api/ollama/unload", {
      method: "POST",
      body: JSON.stringify({ model }),
    });
    await refreshStatus();
    if (hint) hint.textContent = `已停止 ${model}`;
  } catch (e) {
    if (hint) hint.textContent = prevHint;
    appendMessage("assistant", `停止模型失败: ${e.message}`);
    await refreshStatus();
  } finally {
    state.modelSelectBusy = false;
    setModelActionButtonsDisabled(false);
  }
}

async function deleteModelByName(model) {
  if (!model || state.modelDeleteBusy || state.modelSelectBusy) return false;
  if (!confirm(`确定删除模型 ${model}？\n\n将从磁盘移除，不可恢复。`)) return false;

  state.modelDeleteBusy = true;
  try {
    await fetchJSON("/api/ollama/delete", {
      method: "POST",
      body: JSON.stringify({ model }),
    });
    await refreshStatus();
    return true;
  } catch (e) {
    alert(`删除失败: ${e.message}`);
    return false;
  } finally {
    state.modelDeleteBusy = false;
  }
}

async function refreshStatus() {
  try {
    const data = await fetchJSON("/api/status");
    setStatus("#status-ue", data.ue.ok, data.ue.ok ? "在线" : "离线");
    setStatus("#status-ollama", data.ollama.ok, data.ollama.ok ? "在线" : "离线");
    if (!state.modelSelectBusy) {
      applyOllamaModels(data.ollama);
    }
  } catch (_) {
    setStatus("#status-ue", false, "异常");
    setStatus("#status-ollama", false, "异常");
  }
}

async function loadConfig() {
  try {
    const cfg = await fetchJSON("/api/config");
    applyConfig(cfg);
    await refreshStatus();
  } catch (_) {}
}

function applyConfig(cfg) {
  const ueEl = $("#cfg-ue");
  const ollamaEl = $("#cfg-ollama");
  if (ueEl) {
    ueEl.textContent = cfg.ue_bridge_url?.replace("http://", "") || "-";
    ueEl.title = cfg.ue_bridge_url || "";
  }
  if (ollamaEl) {
    ollamaEl.textContent = cfg.ollama_url?.replace("http://", "") || "-";
    ollamaEl.title = cfg.ollama_url || "";
  }

  const projectInput = $("#project-path-input");
  if (projectInput && cfg.ue_project_path && !projectInput.value.trim()) {
    projectInput.value = cfg.ue_project_path;
  }

  state.shellEnabled = cfg.shell_enabled !== false;
  const shellPanel = $("#shell-panel");
  const shellHint = $("#shell-hint");
  if (!state.shellEnabled) {
    shellPanel?.classList.add("disabled");
    if (shellHint) shellHint.textContent = "Shell 已禁用 (ENABLE_SHELL=true)";
    $("#shell-input")?.setAttribute("disabled", "true");
    $("#btn-shell-run")?.setAttribute("disabled", "true");
  } else if (shellHint && cfg.shell_cwd) {
    shellHint.textContent = cfg.shell_cwd;
  }

  updateUeShellChips(cfg.ue_bridge_url);
}

function updateUeShellChips(ueUrl) {
  const container = $("#ue-shell-chips");
  if (!container || !ueUrl) return;
  container.innerHTML = "";
  const healthCmd = `curl.exe ${ueUrl}/api/health`;
  const toolsCmd = `curl.exe ${ueUrl}/api/tools`;
  for (const [label, cmd] of [
    ["health", healthCmd],
    ["tools", toolsCmd],
  ]) {
    const btn = document.createElement("button");
    btn.type = "button";
    btn.className = "chip chip-sm chip-shell";
    btn.dataset.shell = cmd;
    btn.textContent = label;
    btn.addEventListener("click", () => {
      $("#shell-input").value = cmd;
      runShellCommand(cmd);
    });
    container.appendChild(btn);
  }
}

/* ── Shell ── */
function formatBytes(n) {
  if (!n || n <= 0) return "0 B";
  const units = ["B", "KB", "MB", "GB", "TB"];
  let i = 0;
  let v = n;
  while (v >= 1024 && i < units.length - 1) {
    v /= 1024;
    i += 1;
  }
  return `${v.toFixed(i > 0 ? 1 : 0)} ${units[i]}`;
}

function formatOllamaPullLine(data) {
  if (data.error) return `错误: ${data.error}`;
  if (data.status === "success") return "✓ success — 下载完成";
  if (data.status === "pulling manifest") return "pulling manifest…";
  if (data.total != null && data.completed != null) {
    const pct = Math.min(100, Math.round((data.completed / data.total) * 100));
    const digest = data.digest ? ` ${String(data.digest).slice(7, 19)}` : "";
    return `pulling${digest}: ${formatBytes(data.completed)} / ${formatBytes(data.total)} (${pct}%)`;
  }
  return data.status || JSON.stringify(data);
}

function setShellBusy(busy) {
  state.shellBusy = busy;
  const input = $("#shell-input");
  const btn = $("#btn-shell-run");
  if (input) input.disabled = busy || !state.shellEnabled;
  if (btn) btn.disabled = busy || !state.shellEnabled;
}

async function runOllamaPull(model, tileUi) {
  const tag = (model || "").trim();
  if (!tag || tag === "undefined" || state.ollamaPullBusy) return;

  state.ollamaPullBusy = true;
  switchMainTab("shell");
  tileUi?.start();

  const output = $("#shell-output");
  const header = `> ollama pull ${tag}\n`;
  const lines = [];
  let success = false;
  let shellTone = null;

  const syncShell = (tone) => {
    if (tone) shellTone = tone;
    if (!output) return;
    const text = header + lines.join("\n");
    output.textContent = text;
    output.classList.remove("ok", "err");
    if (shellTone === "ok") output.classList.add("ok");
    if (shellTone === "err") output.classList.add("err");
    output.scrollTop = output.scrollHeight;
    persistShellOutput(text, shellTone);
  };

  syncShell(null);

  try {
    const resp = await fetch("/api/ollama/pull", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ model: tag }),
    });

    if (!resp.ok) {
      const err = await resp.json().catch(() => ({}));
      if (resp.status === 404) {
        throw new Error("Pull API 不存在 — 请重启 web_app.py 后 Ctrl+F5 刷新");
      }
      const detail = err.detail;
      throw new Error(typeof detail === "string" ? detail : resp.statusText);
    }

    const reader = resp.body.getReader();
    const decoder = new TextDecoder();
    let buffer = "";

    while (true) {
      const { done, value } = await reader.read();
      if (done) break;
      buffer += decoder.decode(value, { stream: true });
      const parts = buffer.split("\n");
      buffer = parts.pop() || "";

      for (const raw of parts) {
        if (!raw.trim()) continue;
        let data;
        try {
          data = JSON.parse(raw);
        } catch {
          continue;
        }

        const progress = parsePullProgress(data);
        if (data.status === "success") success = true;

        if (progress?.error) {
          tileUi?.setError(progress.error);
          lines.push(`错误: ${progress.error}`);
          syncShell();
          throw new Error(progress.error);
        }

        if (progress?.success) {
          tileUi?.setSuccess();
          lines.push("✓ success — 下载完成");
          syncShell();
          continue;
        }

        if (progress) {
          tileUi?.setProgress(progress.pct ?? null, progress.label);
          const line = formatOllamaPullLine(data);
          if (line.includes("%)") && lines.length && lines[lines.length - 1].includes("%)")) {
            lines[lines.length - 1] = line;
          } else if (!lines.length || lines[lines.length - 1] !== line) {
            lines.push(line);
          }
          syncShell();
        }
      }
    }

    if (success) {
      syncShell("ok");
      await refreshStatus();
    } else {
      const msg = "未收到 Ollama 响应";
      tileUi?.setError(msg);
      lines.push(`错误: ${msg}`);
      syncShell("err");
    }
  } catch (e) {
    tileUi?.setError(e.message);
    if (!lines.some((l) => l.includes(e.message))) lines.push(`错误: ${e.message}`);
    syncShell("err");
  } finally {
    state.ollamaPullBusy = false;
  }
}

function formatShellOutput(result) {
  const parts = [`> ${result.command}`, `exit: ${result.exit_code ?? "?"}`];
  if (result.stdout) parts.push(result.stdout.trimEnd());
  if (result.stderr) parts.push("[stderr]\n" + result.stderr.trimEnd());
  return parts.join("\n");
}

async function runShellCommand(command) {
  if (!command.trim() || state.shellBusy || !state.shellEnabled) return;

  const output = $("#shell-output");
  const input = $("#shell-input");

  setShellBusy(true);
  const pending = `> ${command}\n执行中…`;
  output.textContent = pending;
  output.classList.remove("ok", "err");
  output.scrollTop = output.scrollHeight;
  persistShellOutput(pending, null);

  try {
    const result = await fetchJSON("/api/shell/run", {
      method: "POST",
      body: JSON.stringify({ command: command.trim() }),
    });
    const text = formatShellOutput(result);
    output.textContent = text;
    output.classList.toggle("ok", result.ok);
    output.classList.toggle("err", !result.ok);
    persistShellOutput(text, result.ok ? "ok" : "err");
    if (/^ollama\b/i.test(command.trim())) {
      await refreshStatus();
    }
  } catch (e) {
    const text = `> ${command}\n错误: ${e.message}`;
    output.textContent = text;
    output.classList.add("err");
    persistShellOutput(text, "err");
  } finally {
    setShellBusy(false);
    output.scrollTop = output.scrollHeight;
    input?.focus();
  }
}

async function reloadEnvConfig() {
  if (!confirm("从 mcp_server/.env 重新加载配置？\n\n将清空当前对话会话。")) return;
  const btn = $("#btn-reload-config");
  btn.disabled = true;
  try {
    const data = await fetchJSON("/api/reload", { method: "POST" });
    if (data.config) applyConfig(data.config);
    state.sessionId = null;
    localStorage.removeItem("aiue_session_id");
    $("#session-label").textContent = "";
    await refreshStatus();
    appendMessage("assistant", data.message || "配置已重新加载。");
  } catch (e) {
    appendMessage("assistant", `重新加载失败: ${e.message}`);
  } finally {
    btn.disabled = false;
  }
}

async function waitForServer(maxAttempts = 45) {
  // 先等旧进程退出，再等新进程起来（约 2s 延迟 + 启动时间）
  for (let i = 0; i < maxAttempts; i++) {
    await new Promise((r) => setTimeout(r, 1000));
    try {
      const ctrl = new AbortController();
      const timer = setTimeout(() => ctrl.abort(), 1500);
      const resp = await fetch("/api/status", { signal: ctrl.signal, cache: "no-store" });
      clearTimeout(timer);
      if (resp.ok) return true;
    } catch (_) {}
  }
  return false;
}

async function restartWebService() {
  if (!confirm("将停止当前 Web 服务，并重新执行 python web_app.py。\n\n页面会短暂断开，继续？")) return;
  const btn = $("#btn-restart-web");
  btn.disabled = true;
  appendMessage("assistant", "正在停止并重启 Web（将执行 python web_app.py）…");
  try {
    await fetchJSON("/api/restart", { method: "POST" });
  } catch (_) {
    // 旧进程退出时请求可能中断，属正常
  }
  if (await waitForServer()) {
    location.reload();
  } else {
    appendMessage(
      "assistant",
      "重启超时：服务可能未自动拉起。请在终端手动执行：\ncd mcp_server\npython web_app.py"
    );
    btn.disabled = false;
  }
}

/* ── Chat ── */
function renderMessageBody(role, content) {
  const isPlainStatus = role === "assistant" && /^(思考中\.\.\.|（无回复）)$/.test(content.trim());

  if (role === "user" || isPlainStatus) {
    const p = document.createElement("p");
    p.textContent = content;
    return p;
  }

  const body = document.createElement("div");
  body.className = "md-body";
  body.innerHTML = MarkdownLite.render(content);
  return body;
}

function appendMessage(role, content, toolExecutions = []) {
  const container = $("#messages");
  const div = document.createElement("div");
  div.className = `message ${role}`;

  const avatar = document.createElement("div");
  avatar.className = "avatar";
  avatar.textContent = role === "user" ? "你" : "AI";

  const bubble = document.createElement("div");
  bubble.className = "bubble";
  const bodyEl = renderMessageBody(role, content);
  bubble.appendChild(bodyEl);
  if (role === "assistant" && bodyEl.classList?.contains("md-body")) {
    UeAssetsUI?.enhance(bodyEl, content, toolExecutions);
  }

  if (toolExecutions.length > 0) {
    const badge = document.createElement("span");
    badge.className = "tool-badge";
    badge.textContent = `⚙ ${toolExecutions.length} 个 UE 工具（点击查看）`;
    badge.onclick = () => showToolLog(toolExecutions, true);
    bubble.appendChild(badge);
  }

  div.appendChild(avatar);
  div.appendChild(bubble);
  container.appendChild(div);
  container.scrollTop = container.scrollHeight;
  return div;
}

function closeToolLog() {
  const log = $("#tool-log");
  if (log) log.hidden = true;
  state.toolLogExpanded = false;
  state.toolLogDismissed = true;
  applyToolLogLayout();
}

function showToolLog(executions, force = false) {
  if (!force && state.toolLogDismissed) return;
  const log = $("#tool-log");
  if (!log) return;
  $("#tool-log-content").textContent = executions
    .map((ex) => {
      const s = ex.success ? "✓" : "✗";
      return `${s} ${ex.tool}\n  参数: ${JSON.stringify(ex.params)}\n  结果: ${JSON.stringify(ex.result, null, 2)}`;
    })
    .join("\n\n");
  log.hidden = false;
  state.toolLogDismissed = false;
  applyToolLogLayout();
}

function setSending(sending) {
  state.sending = sending;
  const btn = $("#btn-send");
  btn.disabled = sending;
  btn.querySelector(".send-text").hidden = sending;
  btn.querySelector(".spinner").hidden = !sending;
  $("#chat-input").disabled = sending;
}

async function sendMessage(text) {
  if (!text.trim() || state.sending) return;
  appendMessage("user", text.trim());
  setSending(true);
  const typing = appendMessage("assistant", "思考中...");
  typing.classList.add("typing");

  try {
    const data = await fetchJSON("/api/chat", {
      method: "POST",
      body: JSON.stringify({ message: text.trim(), session_id: state.sessionId }),
    });
    state.sessionId = data.session_id;
    localStorage.setItem("aiue_session_id", state.sessionId);
    $("#session-label").textContent = `Session: ${state.sessionId.slice(0, 8)}…`;
    typing.remove();
    appendMessage("assistant", data.reply, data.tool_executions || []);
    if (data.tool_executions?.length) showToolLog(data.tool_executions);
  } catch (e) {
    typing.remove();
    appendMessage("assistant", `请求失败: ${e.message}`).classList.add("error");
  } finally {
    setSending(false);
    refreshStatus();
  }
}

/* ── Init ── */
initTabs();
initRightSidebarMouseControls();
initToolLogMouseControls();

$("#chat-form").addEventListener("submit", (e) => {
  e.preventDefault();
  const input = $("#chat-input");
  const text = input.value;
  input.value = "";
  input.style.height = "auto";
  sendMessage(text);
});

$("#chat-input").addEventListener("keydown", (e) => {
  if (e.key === "Enter" && !e.shiftKey) {
    e.preventDefault();
    $("#chat-form").dispatchEvent(new Event("submit"));
  }
});

$("#chat-input").addEventListener("input", function () {
  this.style.height = "auto";
  this.style.height = Math.min(this.scrollHeight, 120) + "px";
});

$("#btn-refresh-status").addEventListener("click", refreshStatus);
$("#btn-reload-config").addEventListener("click", reloadEnvConfig);
$("#btn-restart-web").addEventListener("click", restartWebService);

$("#shell-form").addEventListener("submit", (e) => {
  e.preventDefault();
  runShellCommand($("#shell-input").value);
});

$$(".chip-shell").forEach((btn) => {
  btn.addEventListener("click", () => {
    const cmd = btn.dataset.shell;
    $("#shell-input").value = cmd;
    runShellCommand(cmd);
  });
});

$("#btn-clear-shell").addEventListener("click", () => {
  const out = $("#shell-output");
  out.textContent = "# 已清屏";
  out.classList.remove("ok", "err");
  localStorage.removeItem(SHELL_OUTPUT_KEY);
});

$("#btn-clear").addEventListener("click", async () => {
  if (state.sessionId) {
    await fetchJSON("/api/chat/reset", {
      method: "POST",
      body: JSON.stringify({ session_id: state.sessionId }),
    }).catch(() => {});
  }
  $("#messages").innerHTML = "";
  appendMessage("assistant", "对话已清空。");
  closeToolLog();
});

$("#btn-close-log")?.addEventListener("click", (e) => {
  e.preventDefault();
  e.stopPropagation();
  closeToolLog();
});

$$(".chip-prompt").forEach((btn) => {
  btn.addEventListener("click", () => sendMessage(btn.dataset.prompt));
});

if (state.sessionId) {
  $("#session-label").textContent = `Session: ${state.sessionId.slice(0, 8)}…`;
}

refreshStatus();
loadConfig();
restoreShellOutput();
sanitizePullStates();
loadOllamaLibraryLinks();
setInterval(refreshStatus, 15000);
