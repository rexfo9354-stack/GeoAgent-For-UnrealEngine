/**
 * AIUEBridge GUI Demo — 纯前端模拟，无需后端
 */

const state = {
  sending: false,
  toolCount: 3,
  msgCount: 0,
  sessionId: "a3f8c2e1-b7d4-4f9a-9c12-8e5f6a7b8c9d",
  ollama: {
    url: "http://127.0.0.1:11434",
    model: "qwen2.5:7b",
    timeout: 120,
    connected: true,
  },
};

const OLLAMA_STORAGE_KEY = "aiue_demo_ollama_config";

const $ = (sel) => document.querySelector(sel);

const DEMO_TOOL_LOG = [
  {
    tool: "create_blueprint",
    success: true,
    params: { name: "BP_Enemy", path: "/Game/Characters", parent_class: "Character" },
    result: {
      success: true,
      message: "Blueprint created",
      data: { asset_path: "/Game/Characters/BP_Enemy.BP_Enemy" },
    },
  },
  {
    tool: "add_component",
    success: true,
    params: {
      asset_path: "/Game/Characters/BP_Enemy",
      component_class: "StaticMeshComponent",
      component_name: "Mesh",
    },
    result: { success: true, message: "Component added" },
  },
  {
    tool: "export_for_cursor",
    success: true,
    params: { path: "/Game", write_to_file: true, max_assets: 50 },
    result: {
      success: true,
      data: {
        markdown_output_path: "Saved/AIUEBridge/cursor_blueprint_context.md",
        json_output_path: "Saved/AIUEBridge/cursor_blueprint_context.json",
        asset_count: 12,
      },
    },
  },
];

const DEMO_MESSAGES = [
  {
    role: "assistant",
    html: `<p>你好！我是 <strong>AIUEBridge</strong> 助手。你可以用自然语言操作 Unreal Engine，例如：</p>
<ul>
  <li>在 /Game/Characters 创建 BP_Enemy 蓝图</li>
  <li>给蓝图添加 StaticMeshComponent</li>
  <li>导出 /Game 蓝图上下文给 Cursor 写 C++</li>
</ul>`,
  },
  {
    role: "user",
    text: "在 /Game/Characters 下创建名为 BP_Enemy 的 Character 蓝图，并添加 StaticMeshComponent 叫 Mesh",
  },
  {
    role: "assistant",
    html: `<p>已完成以下操作：</p>
<ol>
  <li>创建蓝图 <code>BP_Enemy</code>，父类 <code>Character</code></li>
  <li>添加组件 <code>StaticMeshComponent</code>，名称 <code>Mesh</code></li>
</ol>
<div class="result-card">
  <div class="row"><span class="key">资产路径</span><span class="val">/Game/Characters/BP_Enemy</span></div>
  <div class="row"><span class="key">组件</span><span class="val">Mesh (StaticMeshComponent)</span></div>
  <div class="row"><span class="key">状态</span><span class="val">✓ 已保存</span></div>
</div>`,
    toolExecutions: DEMO_TOOL_LOG.slice(0, 2),
  },
  {
    role: "user",
    text: "导出 /Game 下所有蓝图给 Cursor，写入 cursor_blueprint_context.md",
  },
  {
    role: "assistant",
    html: `<p>已调用 <code>export_for_cursor</code>，扫描 <code>/Game</code> 下 <strong>12</strong> 个相关资产并写入：</p>
<ul>
  <li><code>Saved/AIUEBridge/cursor_blueprint_context.md</code></li>
  <li><code>Saved/AIUEBridge/cursor_blueprint_context.json</code></li>
</ul>
<p>在 Cursor 中 <code>@</code> 引用 Markdown 文件即可开始编写对应 C++ 类。</p>`,
    toolExecutions: [DEMO_TOOL_LOG[2]],
  },
];

const MOCK_RESPONSES = [
  {
    match: /列出|list|扫描|资产/i,
    reply: `<p>在 <code>/Game</code> 下找到 <strong>42</strong> 个资产，其中蓝图 <strong>8</strong> 个：</p>
<ul>
  <li><code>BP_Player</code> — /Game/Characters/BP_Player</li>
  <li><code>BP_Enemy</code> — /Game/Characters/BP_Enemy</li>
  <li><code>WBP_HUD</code> — /Game/UI/WBP_HUD</li>
  <li><code>BPI_Interactable</code> — /Game/Interfaces/BPI_Interactable</li>
</ul>`,
    tools: [{
      tool: "list_assets",
      success: true,
      params: { path: "/Game", recursive: true, class_filter: "Blueprint" },
      result: { success: true, data: { count: 8 } },
    }],
  },
  {
    match: /创建.*蓝图|create.*blueprint/i,
    reply: `<p>已在 <code>/Game/Test</code> 创建 Actor 蓝图 <strong>BP_Demo</strong>。</p>
<div class="result-card">
  <div class="row"><span class="key">路径</span><span class="val">/Game/Test/BP_Demo</span></div>
  <div class="row"><span class="key">父类</span><span class="val">Actor</span></div>
</div>`,
    tools: [{
      tool: "create_blueprint",
      success: true,
      params: { name: "BP_Demo", path: "/Game/Test", parent_class: "Actor" },
      result: { success: true, data: { asset_path: "/Game/Test/BP_Demo.BP_Demo" } },
    }],
  },
  {
    match: /搜索|search|Player/i,
    reply: `<p>搜索到 <strong>3</strong> 个名称包含 "Player" 的资产：</p>
<ul>
  <li><code>BP_Player</code></li>
  <li><code>IA_PlayerMove</code> (Input Action)</li>
  <li><code>IMC_Player</code> (Input Mapping Context)</li>
</ul>`,
    tools: [{
      tool: "search_assets",
      success: true,
      params: { query: "Player", path: "/Game" },
      result: { success: true, data: { count: 3 } },
    }],
  },
  {
    match: /导出|export|cursor|C\+\+/i,
    reply: `<p>已导出 Cursor 上下文到 <code>Saved/AIUEBridge/</code>，共 <strong>12</strong> 个资产。</p>
<p>Markdown 含 UCLASS / UPROPERTY / UINTERFACE 提示，可直接在 Cursor 中引用。</p>`,
    tools: [{
      tool: "export_for_cursor",
      success: true,
      params: { path: "/Game", write_to_file: true },
      result: {
        success: true,
        data: {
          markdown_output_path: "Saved/AIUEBridge/cursor_blueprint_context.md",
          asset_count: 12,
        },
      },
    }],
  },
];

function showToast(msg) {
  const t = $("#toast");
  t.textContent = msg;
  t.hidden = false;
  clearTimeout(showToast._timer);
  showToast._timer = setTimeout(() => { t.hidden = true; }, 2200);
}

function updateOllamaStatus() {
  const el = $("#status-ollama");
  const ok = state.ollama.connected;
  el.classList.toggle("ok", ok);
  el.classList.toggle("err", !ok);
  const label = ok ? `已连接 ${state.ollama.model}` : "未连接";
  el.querySelector(".value").textContent = label;
}

function loadOllamaConfig() {
  try {
    const saved = JSON.parse(localStorage.getItem(OLLAMA_STORAGE_KEY) || "null");
    if (saved) Object.assign(state.ollama, saved);
  } catch (_) {}

  $("#cfg-ollama-url").value = state.ollama.url;
  $("#cfg-ollama-model").value = state.ollama.model;
  $("#cfg-ollama-timeout").value = state.ollama.timeout;

  const preset = $("#cfg-ollama-model-preset");
  const opts = [...preset.options].map((o) => o.value);
  if (opts.includes(state.ollama.model)) {
    preset.value = state.ollama.model;
    $("#cfg-ollama-model").hidden = true;
  } else {
    preset.value = "__custom__";
    $("#cfg-ollama-model").hidden = false;
  }
  updateOllamaStatus();
}

function saveOllamaConfig() {
  state.ollama.url = $("#cfg-ollama-url").value.trim().replace(/\/$/, "");
  state.ollama.model = $("#cfg-ollama-model").value.trim();
  state.ollama.timeout = parseInt($("#cfg-ollama-timeout").value, 10) || 120;
  localStorage.setItem(OLLAMA_STORAGE_KEY, JSON.stringify({
    url: state.ollama.url,
    model: state.ollama.model,
    timeout: state.ollama.timeout,
  }));
  updateOllamaStatus();
}

async function testOllamaConnection() {
  const url = $("#cfg-ollama-url").value.trim().replace(/\/$/, "");
  const model = $("#cfg-ollama-model").value.trim();
  const btn = $("#btn-test-ollama");
  btn.disabled = true;
  btn.textContent = "检测中...";

  await delay(900);

  // Demo：本地地址视为成功，其他地址模拟失败
  const ok = /^https?:\/\/(127\.0\.0\.1|localhost)(:\d+)?$/i.test(url);
  state.ollama.connected = ok;
  state.ollama.url = url;
  state.ollama.model = model;
  updateOllamaStatus();

  btn.disabled = false;
  btn.textContent = "测试连接";
  showToast(ok
    ? `Ollama 连接成功（Demo 模拟）— ${url} / ${model}`
    : `连接失败（Demo 模拟）：请使用 127.0.0.1 或 localhost`);
}

function initOllamaForm() {
  $("#cfg-ollama-model-preset").addEventListener("change", (e) => {
    const custom = e.target.value === "__custom__";
    const input = $("#cfg-ollama-model");
    input.hidden = !custom;
    if (!custom) input.value = e.target.value;
  });

  $("#ollama-form").addEventListener("submit", (e) => {
    e.preventDefault();
    saveOllamaConfig();
    showToast("Ollama 配置已保存");
  });

  $("#btn-test-ollama").addEventListener("click", testOllamaConnection);
}

function updateStats() {
  $("#stat-tools").textContent = state.toolCount;
  $("#stat-msgs").textContent = state.msgCount;
}

function formatToolLog(executions) {
  return executions.map((ex) => {
    const status = ex.success ? "✓" : "✗";
    const cls = ex.success ? "ok" : "fail";
    return `<span class="${cls}">${status} ${ex.tool}</span>\n  参数: ${JSON.stringify(ex.params)}\n  结果: ${JSON.stringify(ex.result, null, 2)}`;
  }).join("\n\n");
}

function showToolLog(executions) {
  const log = $("#tool-log");
  const content = $("#tool-log-content");
  content.innerHTML = formatToolLog(executions);
  log.hidden = false;
}

function appendMessage(role, content, options = {}) {
  const { html, toolExecutions = [] } = options;
  const container = $("#messages");
  const div = document.createElement("div");
  div.className = `message ${role}`;

  const avatar = document.createElement("div");
  avatar.className = "avatar";
  avatar.textContent = role === "user" ? "你" : "AI";

  const bubble = document.createElement("div");
  bubble.className = "bubble";

  if (html) {
    bubble.innerHTML = html;
  } else {
    const p = document.createElement("p");
    p.textContent = content;
    bubble.appendChild(p);
  }

  if (toolExecutions.length > 0) {
    const badge = document.createElement("span");
    badge.className = "tool-badge";
    badge.textContent = `⚙ 执行了 ${toolExecutions.length} 个 UE 工具（点击查看）`;
    badge.onclick = () => showToolLog(toolExecutions);
    bubble.appendChild(badge);
  }

  div.appendChild(avatar);
  div.appendChild(bubble);
  container.appendChild(div);
  container.scrollTop = container.scrollHeight;

  if (role === "user" || role === "assistant") state.msgCount++;
  updateStats();
  return div;
}

function setSending(sending) {
  state.sending = sending;
  const btn = $("#btn-send");
  btn.disabled = sending;
  btn.querySelector(".send-text").hidden = sending;
  btn.querySelector(".spinner").hidden = !sending;
  $("#chat-input").disabled = sending;
}

function findMockResponse(text) {
  for (const m of MOCK_RESPONSES) {
    if (m.match.test(text)) return m;
  }
  return {
    reply: `<p>（Demo 模拟回复）已收到指令：<code>${escapeHtml(text.slice(0, 60))}${text.length > 60 ? "…" : ""}</code></p>
<p>正式环境将调用 Ollama 解析意图并执行 UE Tool。可尝试快捷指令或输入「列出蓝图」「创建蓝图」「导出 Cursor」等关键词。</p>`,
    tools: [],
  };
}

function escapeHtml(s) {
  return s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
}

async function sendMessage(text) {
  if (!text.trim() || state.sending) return;

  appendMessage("user", text.trim());
  setSending(true);

  const typing = appendMessage("assistant", "思考中...");
  typing.classList.add("typing");

  await delay(800 + Math.random() * 600);

  const mock = findMockResponse(text);
  typing.remove();

  appendMessage("assistant", "", {
    html: mock.reply,
    toolExecutions: mock.tools,
  });

  if (mock.tools.length) {
    state.toolCount += mock.tools.length;
    updateStats();
    showToolLog(mock.tools);
  }

  setSending(false);
}

function delay(ms) {
  return new Promise((r) => setTimeout(r, ms));
}

function loadDemoConversation() {
  $("#messages").innerHTML = "";
  state.msgCount = 0;
  state.toolCount = 3;

  for (const msg of DEMO_MESSAGES) {
    appendMessage(msg.role, msg.text || "", {
      html: msg.html,
      toolExecutions: msg.toolExecutions || [],
    });
  }

  showToolLog(DEMO_TOOL_LOG);
  updateStats();
}

function initEvents() {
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

  $("#btn-refresh-status").addEventListener("click", () => {
    updateOllamaStatus();
    showToast("状态已刷新");
  });

  $("#btn-clear").addEventListener("click", () => {
    $("#messages").innerHTML = "";
    state.msgCount = 0;
    state.toolCount = 0;
    appendMessage("assistant", "", {
      html: "<p>对话已清空。请继续输入指令，或点击左侧快捷指令体验 Demo。</p>",
    });
    $("#tool-log").hidden = true;
    updateStats();
  });

  $("#btn-close-log").addEventListener("click", () => {
    $("#tool-log").hidden = true;
  });

  $("#btn-copy-log").addEventListener("click", () => {
    const text = $("#tool-log-content").innerText;
    navigator.clipboard?.writeText(text).then(
      () => showToast("日志已复制到剪贴板"),
      () => showToast("复制失败，请手动选择文本")
    );
  });

  $("#btn-replay").addEventListener("click", loadDemoConversation);

  document.querySelectorAll(".chip").forEach((btn) => {
    btn.addEventListener("click", () => {
      const prompt = btn.dataset.prompt;
      $("#chat-input").value = prompt;
      sendMessage(prompt);
    });
  });
}

$("#session-label").textContent = `Session: ${state.sessionId.slice(0, 8)}...`;
loadOllamaConfig();
initOllamaForm();
initEvents();
loadDemoConversation();
