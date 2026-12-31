#!/usr/bin/env python3
"""Serve the built standalone Pixel Streaming + business panel (dist/).

Also proxies /mag-proxy/* → http://127.0.0.1:8092/dev-api/* so the bigscreen
can bind geomagnetic business data without CORS/auth friction.
"""
from http.server import ThreadingHTTPServer, SimpleHTTPRequestHandler
from pathlib import Path
from urllib.error import HTTPError, URLError
from urllib.request import Request, urlopen
import json
import os
import sys
import time

ROOT = Path(__file__).resolve().parent / "dist"
MAG_API = os.environ.get("MAG_API_BASE", "http://127.0.0.1:8092/dev-api").rstrip("/")
MAG_USER = os.environ.get("MAG_API_USER", "admin")
MAG_PASS = os.environ.get("MAG_API_PASS", "admin123")
MAG_TENANT_ID = int(os.environ.get("MAG_API_TENANT_ID", "1"))

_token = None
_token_expire_at = 0.0


def _login():
    global _token, _token_expire_at
    body = json.dumps(
        {"tenantId": MAG_TENANT_ID, "username": MAG_USER, "password": MAG_PASS}
    ).encode("utf-8")
    req = Request(
        MAG_API + "/auth/login",
        data=body,
        headers={"Content-Type": "application/json; charset=utf-8", "Accept": "application/json"},
        method="POST",
    )
    with urlopen(req, timeout=8) as resp:
        payload = json.loads(resp.read().decode("utf-8", errors="replace"))
    data = (payload or {}).get("data") or {}
    token = data.get("access_token") or data.get("accessToken")
    if not token:
        raise RuntimeError("mag login failed: %s" % payload)
    _token = token
    expire_in = int(data.get("expire_in") or 3600)
    _token_expire_at = time.time() + max(60, expire_in - 120)
    return _token


def _get_token(force=False):
    global _token
    if force or not _token or time.time() >= _token_expire_at:
        return _login()
    return _token


class Handler(SimpleHTTPRequestHandler):
    """优先提供 dist/；找不到时回退到 Web/pixelstreaming 根目录（便于直接预览 scene2 等未打包页面）。"""

    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=str(ROOT), **kwargs)

    def do_OPTIONS(self):
        if self.path.startswith("/mag-proxy"):
            self.send_response(204)
            self.send_header("Access-Control-Allow-Origin", "*")
            self.send_header("Access-Control-Allow-Methods", "GET,POST,PUT,DELETE,OPTIONS")
            self.send_header("Access-Control-Allow-Headers", "Content-Type, Authorization, Accept")
            self.end_headers()
            return
        self.send_error(404)

    def do_GET(self):
        if self.path.startswith("/mag-proxy"):
            return self._proxy_mag("GET")
        path = self.translate_path(self.path)
        if not os.path.exists(path):
            self.directory = str(ROOT.parent)
        try:
            super().do_GET()
        finally:
            self.directory = str(ROOT)

    def do_POST(self):
        if self.path.startswith("/mag-proxy"):
            return self._proxy_mag("POST")
        self.send_error(404)

    def do_PUT(self):
        if self.path.startswith("/mag-proxy"):
            return self._proxy_mag("PUT")
        self.send_error(404)

    def do_DELETE(self):
        if self.path.startswith("/mag-proxy"):
            return self._proxy_mag("DELETE")
        self.send_error(404)

    def do_HEAD(self):
        if self.path.startswith("/mag-proxy"):
            return self._proxy_mag("GET", head_only=True)
        self.do_GET()

    def _proxy_mag(self, method, head_only=False):
        rel = self.path[len("/mag-proxy") :]
        if not rel.startswith("/"):
            rel = "/" + rel
        target = MAG_API + rel
        length = int(self.headers.get("Content-Length") or 0)
        raw = self.rfile.read(length) if length > 0 and method != "GET" else None

        def once(force_login=False):
            token = _get_token(force=force_login)
            headers = {
                "Accept": self.headers.get("Accept") or "application/json",
                "Authorization": "Bearer " + token,
            }
            if raw is not None:
                headers["Content-Type"] = self.headers.get("Content-Type") or "application/json"
            req = Request(target, data=raw, headers=headers, method=method)
            return urlopen(req, timeout=120 if method == "POST" else 20)

        try:
            try:
                resp = once(False)
            except HTTPError as e:
                if e.code in (401, 403):
                    resp = once(True)
                else:
                    body = e.read()
                    self.send_response(e.code)
                    self.send_header("Content-Type", e.headers.get("Content-Type") or "application/json")
                    self.send_header("Access-Control-Allow-Origin", "*")
                    self.send_header("Content-Length", str(len(body)))
                    self.end_headers()
                    if not head_only:
                        self.wfile.write(body)
                    return
            body = b"" if head_only else resp.read()
            self.send_response(getattr(resp, "status", 200))
            ctype = resp.headers.get("Content-Type") or "application/json; charset=utf-8"
            self.send_header("Content-Type", ctype)
            self.send_header("Access-Control-Allow-Origin", "*")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            if not head_only:
                self.wfile.write(body)
        except Exception as exc:
            payload = json.dumps({"code": 502, "msg": "mag-proxy failed: %s" % exc}, ensure_ascii=False).encode(
                "utf-8"
            )
            self.send_response(502)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Access-Control-Allow-Origin", "*")
            self.send_header("Content-Length", str(len(payload)))
            self.end_headers()
            if not head_only:
                self.wfile.write(payload)

    def end_headers(self):
        if not self.path.startswith("/mag-proxy"):
            self.send_header("Access-Control-Allow-Origin", "*")
        if "/yewujiemian/" in self.path or self.path.endswith(".html") or self.path.endswith(".js"):
            self.send_header("Cache-Control", "no-store, no-cache, must-revalidate, max-age=0")
            self.send_header("Pragma", "no-cache")
        super().end_headers()

    def log_message(self, fmt, *args):
        if self.path.startswith("/mag-proxy"):
            sys.stderr.write("[mag-proxy] %s\n" % (fmt % args))
            return
        super().log_message(fmt, *args)


def main():
    if not (ROOT / "index.html").is_file():
        print("缺少 dist/index.html，请先运行: npm run build")
        sys.exit(1)
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 5500
    httpd = None
    for p in range(port, port + 5):
        try:
            httpd = ThreadingHTTPServer(("0.0.0.0", p), Handler)
            port = p
            break
        except OSError:
            continue
    if not httpd:
        print("端口占用")
        sys.exit(1)
    print("=" * 60)
    print("打开: http://127.0.0.1:%s/" % port)
    print("mag 代理: /mag-proxy → %s" % MAG_API)
    print("信令默认: ws://127.0.0.1:80  (UE Viewer Port)")
    print("UE: 启动信令服务器 → 流送关卡/完整编辑器")
    print("本页自带播放器，不需要引擎 Public/player.html")
    print("=" * 60)
    try:
        _login()
        print("mag-proxy 登录成功")
    except Exception as exc:
        print("mag-proxy 预登录失败（首次请求时重试）: %s" % exc)
    httpd.serve_forever()


if __name__ == "__main__":
    main()
