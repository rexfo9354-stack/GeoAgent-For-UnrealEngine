/**
 * web_app.py 正式 Web GUI 界面预览 — 纯前端模拟
 * 对应 mcp_server/static/index.html + app.js 的布局与交互
 */

const state = {
  sending: false,
  sessionId: "b7e2a4f1-3c8d-4e2a-9f11-2d6b8a0e4c21",
};

const $ = (sel) => document.querySelector(sel);

const DEMO_TOOL_LOG = [
  {
    tool: "read_input_mapping",
    success: true,
    params: { asset_path: "/Game/Input/IMC_Default" },
    result: {
      success: true,
      data: {
        name: "IMC_Default",
        mapping_count: 4,
        mappings: [
          { key: "LeftMouseButton", action_name: "DragAction", action_value_type: "Axis2D" },
          { key: "Mouse2D", action_name: "LookAction", action_value_type: "Axis2D" },
          { key: "MouseWheelAxis", action_name: "ZoomAction", action_value_type: "Axis1D" },
          { key: "MiddleMouseButton", action_name: "MiddleClickAction", action_value_type: "Boolean" },
        ],
      },
    },
  },
  {
    tool: "create_input_action",
    success: true,
    params: { name: "DragAction", path: "/Game/Input", value_type: "Axis2D" },
    result: {
      success: true,
      message: "Input Action created successfully",
      data: { path: "/Game/Input/DragAction.DragAction", value_type: "Axis2D" },
    },
  },
  {
    tool: "create_input_mapping",
    success: true,
    params: {
      name: "IMC_Default",
      path: "/Game/Input",
      mappings: [{ action_path: "/Game/Input/DragAction", key: "LeftMouseButton" }],
    },
    result: {
      success: true,
      data: { path: "/Game/Input/IMC_Default.IMC_Default", mapping_count: 1, bindings_applied: 1 },
    },
  },
];

const DEMO_MESSAGES = [
  {
    role: "assistant",
    html: `<p>你好！我是 <strong>AIUEBridge</strong> 助手。你可以用自然语言操作 Unreal Engine，例如：</p>
<ul>
  <li>在 /Game/Characters 创建 BP_Enemy 蓝图</li>
  <li>读取 /Game/Input/IMC_Default 的按键绑定</li>
  <li>创建 DragAction 并绑定到 LeftMouseButton</li>
</ul>`,
  },
  {
    role: "user",
    text: "读取 /Game/Input/IMC_Default 的按键绑定",
  },
  {
    role: "assistant",
    html: `<p>已读取 <code>IMC_Default</code>，共 <strong>4</strong> 条映射：</p>
<div class="result-card">
  <div class="row"><span class="key">LeftMouseButton</span><span class="val">DragAction (Axis2D)</span></div>
  <div class="row"><span class="key">Mouse2D</span><span class="val">LookAction (Axis2D)</span></div>
  <div class="row"><span class="key">MouseWheelAxis</span><span class="val">ZoomAction (Axis1D)</span></div>
  <div class="row"><span class="key">MiddleMouseButton</span><span class="val">MiddleClickAction (Boolean)</span></div>
</div>`,
    toolExecutions: [DEMO_TOOL_LOG[0]],
  },
  {
    role: "user",
    text: "在 /Game/Input 创建 DragAction(Axis2D) 和 IMC_Default 并绑定 LeftMouseButton",
  },
  {
    role: "assistant",
    html: `<p>已完成 Enhanced Input 资产创建与绑定：</p>
<ol>
  <li>创建 <code>DragAction</code>，ValueType = <code>Axis2D</code></li>
  <li>创建 <code>IMC_Default</code></li>
  <li>绑定 <code>DragAction</code> ← <code>LeftMouseButton</code></li>
</ol>
<div class="result-card">
  <div class="row"><span class="key">Action</span><span class="val">/Game/Input/DragAction</span></div>
  <div class="row"><span class="key">IMC</span><span class="val">/Game/Input/IMC_Default</span></div>
  <div class="row"><span class="key">状态</span><span class="val">✓ 已保存到 UE</span></div>
</div>`,
    toolExecutions: DEMO_TOOL_LOG.slice(1),
  },
];

const MOCK_RESPONSES = [
  {
    match: /列出|list|扫描|资产/i,
    reply: `<p>在 <code>/Game</code> 下找到蓝图 <strong>8</strong> 个、Input Action <strong>4</strong> 个：</p>
<ul>
  <li><code>BP_Pawn</code> — /Game/BP_Pawn</li>
  <li><code>DragAction</code> — /Game/Input/DragAction</li>
  <li><code>IMC_Default</code> — /Game/Input/IMC_Default</li>
</ul>`,
    tools: [{
      tool: "list_assets",
      success: true,
      params: { path: "/Game", recursive: true },
      result: { success: true, data: { count: 42 } },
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
      result: { success: true, data: { path: "/Game/Test/BP_Demo.BP_Demo" } },
    }],
  },
  {
    match: /读取.*IMC|read.*mapping|按键绑定/i,
    reply: DEMO_MESSAGES[2].html,
    tools: [DEMO_TOOL_LOG[0]],
  },
  {
    match: /创建.*Input|DragAction|IMC|绑定/i,
    reply: DEMO_MESSAGES[4].html,
    tools: DEMO_TOOL_LOG.slice(1),
  },
  {
    match: /读取.*蓝图|read_blueprint/i,
    reply: `<p>蓝图 <code>BP_Pawn</code> 结构：</p>
<ul>
  <li>父类：<code>Pawn</code></li>
  <li>变量：2 个</li>
  <li>函数：1 个</li>
  <li>组件：1 个 (CapsuleComponent)</li>
</ul>`,
    tools: [{
      tool: "read_blueprint",
      success: true,
      params: { asset_path: "/Game/BP_Pawn" },
      result: { success: true, data: { parent_class: "Pawn", variables: [], functions: [] } },
    }],
  },
  {
    match: /搜索|search|Player/i,
    reply: `<p>搜索到 <strong>3</strong> 个名称包含 "Player" 的资产。</p>`,
    tools: [{
      tool: "search_assets",
      success: true,
      params: { query: "Player", path: "/Game" },
      result: { success: true, data: { count: 3 } },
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

function formatToolLog(executions) {
  return executions.map((ex) => {
    const status = ex.success ? "✓" : "✗";
    return `${status} ${ex.tool}\n  参数: ${JSON.stringify(ex.params)}\n  结果: ${JSON.stringify(ex.result, null, 2)}`;
  }).join("\n\n");
}

function showToolLog(executions) {
  $("#tool-log-content").textContent = formatToolLog(executions);
  $("#tool-log").hidden = false;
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
    reply: `<p>（Demo 模拟）已收到：<code>${escapeHtml(text.slice(0, 80))}</code></p>
<p>正式环境由 <code>web_app.py</code> 调用 Ollama → UE 插件执行 Tool。可尝试左侧快捷指令。</p>`,
    tools: [],
  };
}

function escapeHtml(s) {
  return s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
}

function delay(ms) {
  return new Promise((r) => setTimeout(r, ms));
}

async function sendMessage(text) {
  if (!text.trim() || state.sending) return;

  appendMessage("user", text.trim());
  setSending(true);

  const typing = appendMessage("assistant", "思考中...");
  typing.classList.add("typing");

  await delay(700 + Math.random() * 500);

  const mock = findMockResponse(text);
  typing.remove();

  appendMessage("assistant", "", {
    html: mock.reply,
    toolExecutions: mock.tools,
  });

  if (mock.tools.length) {
    showToolLog(mock.tools);
  }

  setSending(false);
}

function loadDemoConversation() {
  $("#messages").innerHTML = "";
  for (const msg of DEMO_MESSAGES) {
    appendMessage(msg.role, msg.text || "", {
      html: msg.html,
      toolExecutions: msg.toolExecutions || [],
    });
  }
  showToolLog(DEMO_TOOL_LOG);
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
    showToast("状态已刷新（Demo 模拟：UE + Ollama 均已连接）");
  });

  $("#btn-clear").addEventListener("click", () => {
    $("#messages").innerHTML = "";
    appendMessage("assistant", "", {
      html: "<p>对话已清空。请继续输入指令，或点击左侧快捷指令。</p>",
    });
    $("#tool-log").hidden = true;
  });

  $("#btn-close-log").addEventListener("click", () => {
    $("#tool-log").hidden = true;
  });

  $("#btn-replay").addEventListener("click", loadDemoConversation);

  document.querySelectorAll(".chip").forEach((btn) => {
    btn.addEventListener("click", () => {
      sendMessage(btn.dataset.prompt);
    });
  });
}

$("#session-label").textContent = `Session: ${state.sessionId.slice(0, 8)}...`;
initEvents();
loadDemoConversation();
