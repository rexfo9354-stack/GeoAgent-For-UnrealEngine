# -*- coding: utf-8 -*-
"""
AIUEBridge V1.0 — CSDN / 公众号 技术文章封面生成器

设计母题：三段式架构「AI 规划 → MCP/HTTP 通信 → UE C++ 执行」
          中央 28 个发光节点组成一座"桥"，直接呼应文章核心的 28 个 Tool。

产出（同目录）：
  AIUEBridge_Cover.svg   矢量设计稿，可任意缩放 / 直接改文字
  AIUEBridge_Cover.html  浏览器预览壳（Edge headless 截图用）
用 Edge headless 截出 PNG：
  msedge.exe --headless=new --disable-gpu --hide-scrollbars \
    --force-device-scale-factor=1 --window-size=1200,630 \
    --screenshot="<out>.png" "file:///<...>/AIUEBridge_Cover.html"
"""
import math
import os

W, H = 1200, 630
OUT = r"D:\UrealEngie\gameBaseFatapro\Design\AIUEBridge_Cover"
os.makedirs(OUT, exist_ok=True)

PURPLE = '#8B5CF6'
CYAN = '#22D3EE'
AMBER = '#F5A524'
INK = '#EEF4FF'
SUB = '#C9D8F0'
MUTE = '#6E8CAF'
FAINT = '#5C7091'
MONO = "Consolas, 'Courier New', monospace"
SANS = "'Segoe UI', 'Microsoft YaHei', sans-serif"
CJK = "'Microsoft YaHei', 'PingFang SC', sans-serif"

S = []


def a(s):
    S.append(s)


def mix(c1, c2, t):
    c1, c2 = c1.lstrip('#'), c2.lstrip('#')
    p = [int(c1[i:i + 2], 16) for i in (0, 2, 4)]
    q = [int(c2[i:i + 2], 16) for i in (0, 2, 4)]
    return '#%02X%02X%02X' % tuple(round(p[i] + (q[i] - p[i]) * t) for i in range(3))


def bez(p0, c, p2, t):
    u = 1 - t
    return (u * u * p0[0] + 2 * u * t * c[0] + t * t * p2[0],
            u * u * p0[1] + 2 * u * t * c[1] + t * t * p2[1])


# ---------------------------------------------------------------- defs
a('<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %d %d">' % (W, H, W, H))
a('<defs>')
a('<linearGradient id="bg" x1="0" y1="0" x2="1" y2="1">'
  '<stop offset="0" stop-color="#060A12"/>'
  '<stop offset="0.52" stop-color="#0A1322"/>'
  '<stop offset="1" stop-color="#0B1C2E"/></linearGradient>')
a('<linearGradient id="flow" x1="0" y1="0" x2="1" y2="0">'
  '<stop offset="0" stop-color="#8B5CF6"/>'
  '<stop offset="0.5" stop-color="#5B8DEF"/>'
  '<stop offset="1" stop-color="#22D3EE"/></linearGradient>')
a('<linearGradient id="title" x1="0" y1="0" x2="1" y2="0">'
  '<stop offset="0" stop-color="#FFFFFF"/>'
  '<stop offset="1" stop-color="#B9E9FF"/></linearGradient>')
a('<radialGradient id="glowP" cx="0.5" cy="0.5" r="0.5">'
  '<stop offset="0" stop-color="#8B5CF6" stop-opacity="0.34"/>'
  '<stop offset="0.6" stop-color="#8B5CF6" stop-opacity="0.10"/>'
  '<stop offset="1" stop-color="#8B5CF6" stop-opacity="0"/></radialGradient>')
a('<radialGradient id="glowC" cx="0.5" cy="0.5" r="0.5">'
  '<stop offset="0" stop-color="#22D3EE" stop-opacity="0.30"/>'
  '<stop offset="0.6" stop-color="#22D3EE" stop-opacity="0.09"/>'
  '<stop offset="1" stop-color="#22D3EE" stop-opacity="0"/></radialGradient>')
a('<radialGradient id="vignette" cx="0.5" cy="0.45" r="0.78">'
  '<stop offset="0.55" stop-color="#000000" stop-opacity="0"/>'
  '<stop offset="1" stop-color="#000000" stop-opacity="0.55"/></radialGradient>')
a('<pattern id="grid" width="36" height="36" patternUnits="userSpaceOnUse">'
  '<path d="M36 0H0V36" fill="none" stroke="#FFFFFF" stroke-opacity="0.035" stroke-width="1"/></pattern>')
a('<filter id="soft" x="-60%" y="-60%" width="220%" height="220%">'
  '<feGaussianBlur stdDeviation="16"/></filter>')
a('<filter id="glow" x="-120%" y="-120%" width="340%" height="340%">'
  '<feGaussianBlur stdDeviation="3.2" result="b"/>'
  '<feMerge><feMergeNode in="b"/><feMergeNode in="SourceGraphic"/></feMerge></filter>')
a('</defs>')

# ---------------------------------------------------------------- 背景
a('<rect width="%d" height="%d" fill="url(#bg)"/>' % (W, H))
a('<rect width="%d" height="%d" fill="url(#grid)"/>' % (W, H))
a('<circle cx="200" cy="358" r="215" fill="url(#glowP)"/>')
a('<circle cx="1000" cy="358" r="215" fill="url(#glowC)"/>')
a('<ellipse cx="600" cy="430" rx="400" ry="105" fill="url(#glowP)" opacity="0.20"/>')

# 确定性装饰光点
for i in range(46):
    x = 40 + ((i * 173 + 91) % 1120)
    y = 232 + ((i * 97 + 37) % 280)
    r = 0.7 + ((i * 13) % 10) / 10.0
    op = 0.08 + ((i * 7) % 10) / 42.0
    col = PURPLE if x < 400 else (CYAN if x > 800 else '#8FB6E8')
    a('<circle cx="%d" cy="%d" r="%.1f" fill="%s" opacity="%.2f"/>' % (x, y, r, col, op))

# 四角技术标记
for x, y, sx, sy in [(28, 28, 1, 1), (W - 28, 28, -1, 1), (28, H - 28, 1, -1), (W - 28, H - 28, -1, -1)]:
    a('<path d="M%d %d h%d M%d %d v%d" fill="none" stroke="#22D3EE" stroke-opacity="0.35" stroke-width="1.2"/>'
      % (x, y, 16 * sx, x, y, 16 * sy))

# ---------------------------------------------------------------- 标题区
a('<rect x="72" y="46" width="3" height="14" fill="#22D3EE"/>')
a('<text x="86" y="58" font-family="%s" font-size="11.5" letter-spacing="2.8" fill="%s">'
  'UNREAL ENGINE 5.3  /  EDITOR AI MIDDLEWARE</text>' % (MONO, MUTE))

a('<text x="70" y="140" font-family="%s" font-size="76" font-weight="700" letter-spacing="-1.5">'
  '<tspan fill="#A78BFA">AI</tspan><tspan fill="url(#title)">UE</tspan>'
  '<tspan fill="#4DE1FF">Bridge</tspan></text>' % SANS)

# V1.0 徽章
a('<rect x="548" y="98" width="76" height="30" rx="15" fill="#22D3EE" fill-opacity="0.10" '
  'stroke="#22D3EE" stroke-opacity="0.55" stroke-width="1"/>')
a('<text x="586" y="118" text-anchor="middle" font-family="%s" font-size="13" '
  'font-weight="700" letter-spacing="1" fill="#7BE7FF">V1.0</text>' % MONO)

a('<text x="72" y="180" font-family="%s" font-size="23" fill="%s" letter-spacing="0.5">'
  '虚幻编辑器 AI 协同开发中间件</text>' % (CJK, SUB))
a('<text x="72" y="207" font-family="%s" font-size="12" letter-spacing="1.6" fill="%s">'
  'SELF-DEVELOPED UE PLUGIN  ×  MCP SERVER  ×  28 EDITOR TOOLS</text>' % (MONO, FAINT))

# ---------------------------------------------------------------- 三段编号
for cx, label in [(200, '01 / AI PLAN'), (600, '02 / MCP &amp; HTTP'), (1000, '03 / UE EXECUTE')]:
    a('<text x="%d" y="250" text-anchor="middle" font-family="%s" font-size="11" '
      'letter-spacing="2.2" fill="%s">%s</text>' % (cx, MONO, FAINT, label))

# ---------------------------------------------------------------- 01 AI 规划层（神经网络）
a('<circle cx="200" cy="358" r="122" fill="none" stroke="#8B5CF6" stroke-opacity="0.28" '
  'stroke-width="1.2" stroke-dasharray="3 7"/>')
L1 = [(138, y) for y in (302, 336, 370, 404)]
L2 = [(196, y) for y in (320, 356, 392)]
L3 = [(252, y) for y in (338, 374)]
for x1, y1 in L1:
    for x2, y2 in L2:
        a('<line x1="%d" y1="%d" x2="%d" y2="%d" stroke="#A78BFA" '
          'stroke-opacity="0.42" stroke-width="1.2"/>' % (x1, y1, x2, y2))
for x1, y1 in L2:
    for x2, y2 in L3:
        a('<line x1="%d" y1="%d" x2="%d" y2="%d" stroke="#C4B5FD" '
          'stroke-opacity="0.48" stroke-width="1.2"/>' % (x1, y1, x2, y2))
for layer, col in [(L1, '#C4B5FD'), (L2, '#D6C9FF'), (L3, '#A78BFA')]:
    for x, y in layer:
        a('<circle cx="%d" cy="%d" r="11" fill="%s" opacity="0.14"/>' % (x, y, col))
        a('<circle cx="%d" cy="%d" r="5" fill="%s" filter="url(#glow)"/>' % (x, y, col))

# ---------------------------------------------------------------- 02 桥 / 28 TOOLS
P0, C, P2 = (310, 405), (600, 272), (890, 405)
a('<path d="M310 405 Q600 272 890 405" fill="none" stroke="url(#flow)" '
  'stroke-width="26" opacity="0.20" filter="url(#soft)"/>')
a('<path d="M310 405 Q600 272 890 405" fill="none" stroke="url(#flow)" '
  'stroke-width="2.6" opacity="0.92"/>')
a('<path d="M310 428 Q600 295 890 428" fill="none" stroke="#8FB6E8" '
  'stroke-opacity="0.24" stroke-width="1" stroke-dasharray="2 9"/>')

for i in range(28):
    t = i / 27.0
    x, y = bez(P0, C, P2, t)
    col = mix(PURPLE, CYAN, t)
    sz = 7.0 + 2.6 * math.sin(math.pi * t)
    a('<rect x="%.1f" y="%.1f" width="%.1f" height="%.1f" rx="1" fill="%s" '
      'transform="rotate(45 %.1f %.1f)" filter="url(#glow)" opacity="0.96"/>'
      % (x - sz / 2, y - sz / 2, sz, sz, col, x, y))

# 桥两端箭头
a('<path d="M306 397 l10 8 -10 8" fill="none" stroke="#A78BFA" stroke-width="2" '
  'stroke-linecap="round" stroke-linejoin="round" opacity="0.9"/>')
a('<path d="M894 397 l-10 8 10 8" fill="none" stroke="#4DE1FF" stroke-width="2" '
  'stroke-linecap="round" stroke-linejoin="round" opacity="0.9"/>')

a('<text x="600" y="300" text-anchor="middle" font-family="%s" font-size="13" '
  'letter-spacing="2.4" fill="%s">MCP  /  HTTP  :18765</text>' % (MONO, '#A9BBD6'))
a('<text x="600" y="452" text-anchor="middle" font-family="%s" font-size="30" '
  'font-weight="700" letter-spacing="1" fill="%s">28 <tspan font-size="21" '
  'letter-spacing="4" fill="%s">TOOLS</tspan></text>' % (SANS, AMBER, '#FFD98A'))
a('<text x="600" y="476" text-anchor="middle" font-family="%s" font-size="11.5" '
  'fill="%s">AI 可调用的编辑器工具集</text>' % (CJK, SUB))

# ---------------------------------------------------------------- 03 UE 执行层
a('<circle cx="1000" cy="358" r="122" fill="none" stroke="#22D3EE" stroke-opacity="0.16" '
  'stroke-width="1" stroke-dasharray="3 7"/>')


def bp_node(x, y, w=58, h=26, op=0.55):
    a('<g opacity="%.2f">' % op)
    a('<rect x="%d" y="%d" width="%d" height="%d" rx="4" fill="#0E2A3A" '
      'stroke="#22D3EE" stroke-width="1"/>' % (x, y, w, h))
    a('<rect x="%d" y="%d" width="%d" height="8" rx="3" fill="#22D3EE" '
      'fill-opacity="0.30"/>' % (x + 1, y + 1, w - 2))
    for dy in (16, 22):
        a('<circle cx="%d" cy="%d" r="1.8" fill="#7BE7FF"/>' % (x, y + dy))
        a('<circle cx="%d" cy="%d" r="1.8" fill="#7BE7FF"/>' % (x + w, y + dy))
    a('</g>')


bp_node(892, 288, 62, 26, 0.50)
bp_node(1042, 402, 58, 26, 0.42)

# 等距线框立方体
cx, cy, s, hh = 1000, 350, 62, 76
dx = s * 0.866
T = (cx, cy - s)
R = (cx + dx, cy - s / 2)
B = (cx, cy)
L = (cx - dx, cy - s / 2)
R2 = (R[0], R[1] + hh)
B2 = (B[0], B[1] + hh)
L2 = (L[0], L[1] + hh)


def poly(pts, fill_op, stroke_op=0.85):
    p = ' '.join('%.1f,%.1f' % q for q in pts)
    a('<polygon points="%s" fill="#22D3EE" fill-opacity="%.3f" stroke="#4DE1FF" '
      'stroke-opacity="%.2f" stroke-width="1.6" stroke-linejoin="round"/>'
      % (p, fill_op, stroke_op))


poly([L, B, B2, L2], 0.055, 0.55)
poly([B, R, R2, B2], 0.115, 0.65)
poly([T, R, B, L], 0.16, 0.95)
# 隐藏棱（虚线）
a('<line x1="%.1f" y1="%.1f" x2="%.1f" y2="%.1f" stroke="#4DE1FF" '
  'stroke-opacity="0.28" stroke-width="1" stroke-dasharray="3 5"/>'
  % (B[0], B[1], B[0], B[1] - s))
# 顶面高光点
a('<circle cx="%.1f" cy="%.1f" r="3" fill="#9FF0FF" filter="url(#glow)"/>' % (T[0], T[1]))
a('<circle cx="%.1f" cy="%.1f" r="2.4" fill="#9FF0FF"/>' % (R[0], R[1]))
a('<circle cx="%.1f" cy="%.1f" r="2.4" fill="#9FF0FF"/>' % (L[0], L[1]))

# ---------------------------------------------------------------- 三段底部标签
a('<text x="200" y="452" text-anchor="middle" font-family="%s" font-size="17" '
  'font-weight="600" fill="%s">AI 规划层</text>' % (CJK, INK))
a('<text x="200" y="476" text-anchor="middle" font-family="%s" font-size="10.5" '
  'letter-spacing="1.1" fill="%s">CURSOR  ·  OLLAMA  ·  LLM</text>' % (MONO, '#9C86D8'))

a('<text x="1000" y="452" text-anchor="middle" font-family="%s" font-size="17" '
  'font-weight="600" fill="%s">UE 执行层</text>' % (CJK, INK))
a('<text x="1000" y="476" text-anchor="middle" font-family="%s" font-size="10.5" '
  'letter-spacing="1.1" fill="%s">C++  ·  BLUEPRINT  ·  EDITOR API</text>' % (MONO, '#6FC3DC'))

# ---------------------------------------------------------------- 底部标签条
a('<line x1="72" y1="524" x2="1128" y2="524" stroke="#FFFFFF" stroke-opacity="0.09" stroke-width="1"/>')
tags = ['UE 5.3', 'C++', 'MCP', 'FastAPI', 'Cursor', 'Ollama', 'Blueprint']
x = 72
for tag in tags:
    w = int(len(tag) * 7.1 + 26)
    a('<rect x="%d" y="548" width="%d" height="25" rx="12.5" fill="#FFFFFF" '
      'fill-opacity="0.045" stroke="#FFFFFF" stroke-opacity="0.11" stroke-width="1"/>'
      % (x, w))
    a('<text x="%d" y="565" text-anchor="middle" font-family="%s" font-size="11" '
      'fill="%s">%s</text>' % (x + w / 2, MONO, '#9DB2D0', tag))
    x += w + 9
a('<text x="1128" y="565" text-anchor="end" font-family="%s" font-size="11.5" '
  'letter-spacing="1.6" fill="%s">AI PLAN  &#8594;  MCP  &#8594;  UE EXECUTE</text>' % (MONO, MUTE))

# 暗角
a('<rect width="%d" height="%d" fill="url(#vignette)"/>' % (W, H))
a('</svg>')

svg = '\n'.join(S)

svg_path = os.path.join(OUT, 'AIUEBridge_Cover.svg')
with open(svg_path, 'w', encoding='utf-8') as f:
    f.write(svg)

html = ('<!DOCTYPE html>\n<html><head><meta charset="utf-8">'
        '<meta name="viewport" content="width=device-width,initial-scale=1">'
        '<title>AIUEBridge V1.0 Cover</title>'
        '<style>html,body{margin:0;padding:0;width:100%%;height:100%%;overflow:hidden;'
        'background:#060A12}svg{display:block;width:100%%;height:auto}</style>'
        '</head><body>\n%s\n</body></html>' % svg)
with open(os.path.join(OUT, 'AIUEBridge_Cover.html'), 'w', encoding='utf-8') as f:
    f.write(html)

print('SVG  :', svg_path, len(svg), 'chars')
print('HTML :', os.path.join(OUT, 'AIUEBridge_Cover.html'))
