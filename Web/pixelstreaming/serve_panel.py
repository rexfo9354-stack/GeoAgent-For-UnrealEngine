#!/usr/bin/env python3
"""
同源代理：面板 + Pixel Streaming Viewer(80) 合并到同一端口，消除 iframe 跨域。

用法:
  python serve_panel.py
  浏览器打开 http://127.0.0.1:5500/business-panel.html

默认把 /ps/ 代理到 http://127.0.0.1:80/ （UE Viewer Port）
"""

from __future__ import annotations

import argparse
import http.client
import mimetypes
import os
import socket
import sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import unquote, urlparse

ROOT = Path(__file__).resolve().parent
BRIDGE_JS = r"""
(function () {
  if (window.__gameBasePsBridge) return;
  window.__gameBasePsBridge = true;

  function findPS() {
    if (window.pixelStreaming && window.pixelStreaming.emitUIInteraction)
      return window.pixelStreaming;
    if (typeof window.emitUIInteraction === "function")
      return {
        emitUIInteraction: window.emitUIInteraction.bind(window),
        addResponseEventListener: window.addResponseEventListener
          ? window.addResponseEventListener.bind(window)
          : null,
      };
    // 部分官方前端挂在模块闭包，尝试常见全局
    if (window.ue && window.ue.emitUIInteraction)
      return { emitUIInteraction: window.ue.emitUIInteraction.bind(window.ue) };
    return null;
  }

  function reply(data) {
    try {
      parent.postMessage({ source: "gameBase-ps", type: "response", data: String(data) }, "*");
    } catch (e) {}
  }

  function bindResponse(ps) {
    try {
      if (ps && typeof ps.addResponseEventListener === "function") {
        ps.addResponseEventListener("gameBaseBusiness", reply);
      }
    } catch (e) {}
  }

  window.addEventListener("message", function (ev) {
    var msg = ev.data;
    if (!msg || msg.source !== "gameBase-panel") return;
    if (msg.type === "emit") {
      var ps = findPS();
      if (!ps) {
        parent.postMessage(
          { source: "gameBase-ps", type: "log", data: "player 内未找到 emitUIInteraction，请先点播放器画面完成连接" },
          "*"
        );
        return;
      }
      bindResponse(ps);
      try {
        var payload = msg.payload;
        if (typeof payload === "string") {
          try {
            payload = JSON.parse(payload);
          } catch (e) {}
        }
        try {
          ps.emitUIInteraction(payload);
        } catch (e1) {
          ps.emitUIInteraction(typeof payload === "string" ? payload : JSON.stringify(payload));
        }
        parent.postMessage(
          {
            source: "gameBase-ps",
            type: "log",
            data: "SENT → " + (typeof payload === "string" ? payload : JSON.stringify(payload)),
          },
          "*"
        );
      } catch (err) {
        parent.postMessage(
          { source: "gameBase-ps", type: "log", data: "SEND ERROR: " + err },
          "*"
        );
      }
    }
    if (msg.type === "ping") {
      parent.postMessage(
        { source: "gameBase-ps", type: "pong", data: findPS() ? "ready" : "no-api-yet" },
        "*"
      );
    }
  });

  // 主动告知父页面已注入
  parent.postMessage({ source: "gameBase-ps", type: "log", data: "PS bridge injected (same-origin proxy)" }, "*");
})();
"""


class Handler(BaseHTTPRequestHandler):
    viewer_host = "127.0.0.1"
    viewer_port = 80

    def log_message(self, fmt: str, *args) -> None:
        sys.stderr.write("%s - %s\n" % (self.address_string(), fmt % args))

    def do_GET(self) -> None:
        self._handle()

    def do_POST(self) -> None:
        self._handle()

    def do_OPTIONS(self) -> None:
        self.send_response(204)
        self._cors()
        self.end_headers()

    def _cors(self) -> None:
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Methods", "GET,POST,OPTIONS")
        self.send_header("Access-Control-Allow-Headers", "*")

    def _handle(self) -> None:
        parsed = urlparse(self.path)
        path = unquote(parsed.path)

        if path.startswith("/ps"):
            self._proxy(path[3:] or "/", parsed.query)
            return

        if path == "/bridge.js":
            data = BRIDGE_JS.encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "application/javascript; charset=utf-8")
            self.send_header("Content-Length", str(len(data)))
            self._cors()
            self.end_headers()
            self.wfile.write(data)
            return

        # static files
        rel = path.lstrip("/") or "business-panel.html"
        if ".." in rel:
            self.send_error(400)
            return
        file_path = (ROOT / rel).resolve()
        if not str(file_path).startswith(str(ROOT)) or not file_path.is_file():
            self.send_error(404)
            return
        data = file_path.read_bytes()
        ctype = mimetypes.guess_type(str(file_path))[0] or "application/octet-stream"
        self.send_response(200)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(data)))
        self._cors()
        self.end_headers()
        self.wfile.write(data)

    def _proxy(self, upstream_path: str, query: str) -> None:
        if not upstream_path.startswith("/"):
            upstream_path = "/" + upstream_path
        target = upstream_path + (("?" + query) if query else "")

        try:
            conn = http.client.HTTPConnection(self.viewer_host, self.viewer_port, timeout=30)
            headers = {k: v for k, v in self.headers.items() if k.lower() not in ("host", "content-length")}
            headers["Host"] = "%s:%s" % (self.viewer_host, self.viewer_port)
            body = None
            if self.command == "POST":
                length = int(self.headers.get("Content-Length", "0") or 0)
                body = self.rfile.read(length) if length else None
            conn.request(self.command, target, body=body, headers=headers)
            resp = conn.getresponse()
            raw = resp.read()
            content_type = resp.getheader("Content-Type", "application/octet-stream")

            # 注入 bridge：改写 HTML，并修正根路径资源到 /ps/
            if "text/html" in content_type.lower():
                try:
                    text = raw.decode("utf-8", errors="ignore")
                    inject = '<script src="/bridge.js"></script></body>'
                    if "</body>" in text.lower():
                        # case-insensitive replace once
                        idx = text.lower().rfind("</body>")
                        text = text[:idx] + '<script src="/bridge.js"></script>' + text[idx:]
                    else:
                        text += "\n" + inject
                    # 粗略把绝对根路径资源指到代理前缀（避免 CSS/JS 404）
                    text = text.replace('href="/', 'href="/ps/')
                    text = text.replace("href='/", "href='/ps/")
                    text = text.replace('src="/', 'src="/ps/')
                    text = text.replace("src='/", "src='/ps/")
                    # 不要把 bridge 自己改坏
                    text = text.replace('src="/ps/bridge.js"', 'src="/bridge.js"')
                    raw = text.encode("utf-8")
                    content_type = "text/html; charset=utf-8"
                except Exception as ex:
                    sys.stderr.write("inject failed: %s\n" % ex)

            self.send_response(resp.status)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(raw)))
            # 去掉 frame 限制
            self.send_header("Content-Security-Policy", "")
            self._cors()
            self.end_headers()
            self.wfile.write(raw)
            conn.close()
        except Exception as ex:
            msg = ("Proxy error → http://%s:%s%s\n%s\n"
                   "请确认 UE 已「启动信令服务器」，Viewer Port=80。"
                   % (self.viewer_host, self.viewer_port, target, ex)).encode("utf-8")
            self.send_response(502)
            self.send_header("Content-Type", "text/plain; charset=utf-8")
            self.send_header("Content-Length", str(len(msg)))
            self.end_headers()
            self.wfile.write(msg)


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=5500)
    ap.add_argument("--viewer-host", default="127.0.0.1")
    ap.add_argument("--viewer-port", type=int, default=80)
    args = ap.parse_args()

    Handler.viewer_host = args.viewer_host
    Handler.viewer_port = args.viewer_port

    # 允许端口占用时换端口
    port = args.port
    httpd = None
    for p in range(port, port + 5):
        try:
            httpd = ThreadingHTTPServer(("0.0.0.0", p), Handler)
            port = p
            break
        except OSError:
            continue
    if not httpd:
        print("无法绑定端口", file=sys.stderr)
        sys.exit(1)

    print("=" * 60)
    print("业务面板(同源代理)  http://127.0.0.1:%s/business-panel.html" % port)
    print("代理 Viewer         /ps/  →  http://%s:%s/" % (args.viewer_host, args.viewer_port))
    print("请先在 UE「像素流送」点：启动信令服务器 → 流送关卡/完整编辑器")
    print("=" * 60)
    try:
        httpd.serve_forever()
    except KeyboardInterrupt:
        print("\nstopped")


if __name__ == "__main__":
    main()
