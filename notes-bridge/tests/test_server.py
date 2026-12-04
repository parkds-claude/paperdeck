"""server 시험: 실제 HTTP 로 경로 · 상태 코드를 본다. 메모 앱 대신 가짜 쓰기."""
import http.client
import json
import socket
import threading
import time
import unittest

from bridge import protocol
from bridge.notes_writer import NotesError
from bridge.server import make_server

KEY = bytes(range(32))


class FakeWriter:
    def __init__(self):
        self.puts = []
        self.fail = False

    def put(self, n, html):
        if self.fail:
            raise NotesError("메모 앱 허락이 없다")
        self.puts.append((n, html))
        return "id-%d" % n


class ServerTest(unittest.TestCase):
    def setUp(self):
        self.writer = FakeWriter()
        self.clock = [1000.0]
        self.srv = make_server("127.0.0.1", 0, KEY, self.writer, clock=lambda: self.clock[0], read_timeout=0.5)
        self.port = self.srv.server_address[1]
        self.t = threading.Thread(target=self.srv.serve_forever, daemon=True)
        self.t.start()

    def tearDown(self):
        self.srv.shutdown()
        self.srv.server_close()

    def req(self, method, path, body=None, headers=None):
        c = http.client.HTTPConnection("127.0.0.1", self.port, timeout=5)
        c.request(method, path, body=body, headers=headers or {})
        r = c.getresponse()
        data = r.read()
        c.close()
        return r.status, (json.loads(data) if data else None)

    def nonce(self):
        st, d = self.req("GET", "/papermemo/v1/challenge")
        self.assertEqual(st, 200)
        return d["nonce"]

    def post(self, memo, nonce=None, sig=None, raw=None):
        body = raw if raw is not None else json.dumps(memo, ensure_ascii=False).encode()
        nonce = nonce or self.nonce()
        sig = sig if sig is not None else protocol.sign(KEY, nonce, body)
        return self.req("POST", "/papermemo/v1/memo", body,
                        {"X-Memo-Nonce": nonce, "X-Memo-Sig": sig, "Content-Type": "application/json"})

    def test_health(self):
        self.assertEqual(self.req("GET", "/papermemo/v1/health"), (200, {"ok": True}))

    def test_ok(self):
        st, d = self.post({"n": 1, "name": "01_장보기", "text": "장보기\n우유"})
        self.assertEqual((st, d), (200, {"ok": True}))
        self.assertEqual(self.writer.puts, [(1, "<h1>장보기</h1><ul><li>우유</li></ul>")])

    def test_bad_sig(self):
        st, _ = self.post({"n": 1, "name": "01", "text": "x"}, sig="0" * 64)
        self.assertEqual(st, 401)
        self.assertEqual(self.writer.puts, [])

    def test_missing_headers(self):
        st, _ = self.req("POST", "/papermemo/v1/memo", b"{}")
        self.assertEqual(st, 401)

    def test_replay(self):
        n = self.nonce()
        memo = {"n": 1, "name": "01", "text": "x"}
        self.assertEqual(self.post(memo, nonce=n)[0], 200)
        self.assertEqual(self.post(memo, nonce=n)[0], 409, "같은 nonce 두 번")
        self.assertEqual(len(self.writer.puts), 1)

    def test_expired(self):
        n = self.nonce()
        self.clock[0] += protocol.NONCE_TTL_S + 1
        self.assertEqual(self.post({"n": 1, "name": "01", "text": "x"}, nonce=n)[0], 409)

    def test_bad_sig_does_not_burn_nonce(self):
        # 서명이 틀린 요청이 남의 nonce 를 써 버리지 못한다
        n = self.nonce()
        memo = {"n": 1, "name": "01", "text": "x"}
        self.assertEqual(self.post(memo, nonce=n, sig="0" * 64)[0], 401)
        self.assertEqual(self.post(memo, nonce=n)[0], 200)

    def test_bad_body(self):
        self.assertEqual(self.post(None, raw=b'{"n": "x"}')[0], 400)

    def test_too_large(self):
        n = self.nonce()
        c = http.client.HTTPConnection("127.0.0.1", self.port, timeout=5)
        c.putrequest("POST", "/papermemo/v1/memo")
        c.putheader("Content-Length", str(protocol.MAX_BODY + 1))
        c.putheader("X-Memo-Nonce", n)
        c.putheader("X-Memo-Sig", "0" * 64)
        c.endheaders()
        r = c.getresponse()
        self.assertEqual(r.status, 413)
        c.close()

    def test_bad_header_format_does_not_read_body(self):
        # 머리가 꼴에 맞지 않으면 본문을 기다리지 않고 401 로 끊는다(본문을 보내지 않음)
        c = http.client.HTTPConnection("127.0.0.1", self.port, timeout=3)
        c.putrequest("POST", "/papermemo/v1/memo")
        c.putheader("Content-Length", "1000")
        c.putheader("X-Memo-Nonce", "not-hex")
        c.putheader("X-Memo-Sig", "0" * 64)
        c.endheaders()
        t = time.time()
        r = c.getresponse()
        self.assertEqual(r.status, 401)
        self.assertLess(time.time() - t, 0.4, "본문을 기다리지 않는다")
        c.close()

    def test_stalled_client_does_not_block(self):
        # 본문을 다 보내지 않고 멈춘 연결이 서버를 오래 막지 않는다
        s = socket.create_connection(("127.0.0.1", self.port), timeout=3)
        s.sendall(b"POST /papermemo/v1/memo HTTP/1.1\r\nHost: x\r\nContent-Length: 100\r\n"
                  b"X-Memo-Nonce: " + b"a" * 32 + b"\r\nX-Memo-Sig: " + b"b" * 64 + b"\r\n\r\nabc")
        t = time.time()
        self.assertEqual(self.req("GET", "/papermemo/v1/health")[0], 200)
        self.assertLess(time.time() - t, 2.5)
        s.close()

    def test_notes_failure(self):
        self.writer.fail = True
        self.assertEqual(self.post({"n": 1, "name": "01", "text": "x"})[0], 503)

    def test_unknown_path(self):
        self.assertEqual(self.req("GET", "/")[0], 404)
        self.assertEqual(self.req("GET", "/papermemo/v1/memo")[0], 405)
        self.assertEqual(self.req("POST", "/papermemo/v1/challenge", b"")[0], 405)


if __name__ == "__main__":
    unittest.main()
