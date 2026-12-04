"""notes-bridge 서버: 127.0.0.1 에서 PaperDIY 메모를 받는다(HTTPS 터널 뒤).

GET  /papermemo/v1/health     → {"ok": true}
GET  /papermemo/v1/challenge  → {"nonce": "…"}
POST /papermemo/v1/memo       머리 X-Memo-Nonce · X-Memo-Sig, 본문 {"n", "name", "text"}
     200 받음 · 400 꼴 틀림 · 401 서명 · 409 nonce · 411 길이 없음 · 413 너무 큼 · 503 메모 앱

한 번에 요청 하나만 처리한다(메모 앱 쓰기가 겹치지 않게). 메모 글은 기록하지 않는다.
실행: python3 -m bridge.server (열쇠는 키체인 paperdeck.notes-bridge / paperdiy)
"""
import http.server
import json
import logging
import os
import re
import subprocess
import sys
import time

from . import protocol
from .notes_writer import NotesError, NotesWriter
from .render import to_html

PREFIX = "/papermemo/v1/"
log = logging.getLogger("notes-bridge")


HEX32 = re.compile(r"[0-9a-f]{32}\Z")
HEX64 = re.compile(r"[0-9a-f]{64}\Z")


class Handler(http.server.BaseHTTPRequestHandler):
    server_version = "notes-bridge/1"
    sys_version = ""
    timeout = 10  # 소켓 읽기 시간 제한(초). 멈춘 연결 하나가 서버를 세우지 못하게 한다

    def log_message(self, fmt, *args):  # 기본 기록(요청 줄)은 끈다. 아래 _done 이 남긴다
        pass

    def _send(self, code, obj):
        data = json.dumps(obj, ensure_ascii=False).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def _done(self, code, obj, note=""):
        self._send(code, obj)
        log.info("%s %s → %d %s", self.command, self.path, code, note)

    def do_GET(self):
        s = self.server
        if self.path == PREFIX + "health":
            return self._done(200, {"ok": True})
        if self.path == PREFIX + "challenge":
            return self._done(200, {"nonce": s.book.issue(s.clock())})
        if self.path == PREFIX + "memo":
            return self._done(405, {"ok": False, "error": "method"})
        return self._done(404, {"ok": False, "error": "path"})

    def do_POST(self):
        s = self.server
        if self.path in (PREFIX + "health", PREFIX + "challenge"):
            self.close_connection = True
            return self._done(405, {"ok": False, "error": "method"})
        if self.path != PREFIX + "memo":
            self.close_connection = True
            return self._done(404, {"ok": False, "error": "path"})
        try:
            length = int(self.headers.get("Content-Length", ""))
        except ValueError:
            self.close_connection = True
            return self._done(411, {"ok": False, "error": "length"})
        if length < 0 or length > protocol.MAX_BODY:
            self.close_connection = True  # 본문을 읽지 않고 끊는다
            return self._done(413, {"ok": False, "error": "too large"}, "%d바이트" % length)
        nonce = self.headers.get("X-Memo-Nonce", "")
        sig = self.headers.get("X-Memo-Sig", "")
        if not HEX32.match(nonce) or not HEX64.match(sig):
            self.close_connection = True  # 꼴이 틀리면 본문을 기다리지 않는다
            return self._done(401, {"ok": False, "error": "signature"}, "머리 꼴")
        try:
            body = self.rfile.read(length)
        except OSError:  # 시간 제한(socket.timeout 포함)
            self.close_connection = True
            return
        if len(body) != length:
            self.close_connection = True
            return
        if not protocol.verify(s.key, nonce, body, sig):
            return self._done(401, {"ok": False, "error": "signature"})
        if not s.book.take(nonce, s.clock()):
            return self._done(409, {"ok": False, "error": "nonce"})
        try:
            memo = protocol.parse_memo(body)
        except ValueError as e:
            return self._done(400, {"ok": False, "error": "body"}, str(e))
        try:
            s.writer.put(memo.n, to_html(memo.text, memo.name))
        except NotesError as e:
            return self._done(503, {"ok": False, "error": "notes"}, "메모 %d: %s" % (memo.n, e))
        return self._done(200, {"ok": True}, "메모 %d, %d바이트" % (memo.n, len(body)))


class Server(http.server.HTTPServer):
    allow_reuse_address = True


def make_server(host, port, key, writer, clock=time.time, read_timeout=Handler.timeout):
    handler = type("BridgeHandler", (Handler,), {"timeout": read_timeout})
    srv = Server((host, port), handler)
    srv.key = key
    srv.writer = writer
    srv.book = protocol.NonceBook()
    srv.clock = clock
    return srv


def load_key():
    out = subprocess.run(["/usr/bin/security", "find-generic-password", "-s", "paperdeck.notes-bridge",
                          "-a", "paperdiy", "-w"], capture_output=True, text=True)
    hexkey = out.stdout.strip()
    if out.returncode != 0 or len(hexkey) != 64:
        raise SystemExit("열쇠가 없다. tools/make_key.sh 를 먼저 돌린다")
    return bytes.fromhex(hexkey)


def main():
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(message)s", stream=sys.stdout)
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    port = int(os.environ.get("NOTES_BRIDGE_PORT", "5107"))
    writer = NotesWriter(os.path.join(root, "state"), folder=os.environ.get("NOTES_BRIDGE_FOLDER", "PaperDeck"))
    srv = make_server("127.0.0.1", port, load_key(), writer)
    log.info("notes-bridge 시작: 127.0.0.1:%d, 폴더 %s", port, writer.folder)
    srv.serve_forever()


if __name__ == "__main__":
    main()
