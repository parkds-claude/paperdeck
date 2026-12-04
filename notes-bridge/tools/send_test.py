#!/usr/bin/env python3
"""시험 메모 하나를 기기처럼 서명해 보낸다(책상에서 허락 창을 띄우고 길을 확인할 때).

쓰는 법: python3 tools/send_test.py [주소] [번호]
  주소 기본값 http://127.0.0.1:5107/papermemo/v1/
  번호 기본값 999(시험용. 메모 앱에 "notes-bridge 시험" 메모가 생긴다)
열쇠는 키체인에서 읽고 화면에 보이지 않는다.
"""
import json
import os
import subprocess
import sys
import time
import urllib.request

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from bridge import protocol  # noqa: E402

base = sys.argv[1] if len(sys.argv) > 1 else "http://127.0.0.1:5107/papermemo/v1/"
n = int(sys.argv[2]) if len(sys.argv) > 2 else 999
key = subprocess.run(["/usr/bin/security", "find-generic-password", "-s", "paperdeck.notes-bridge", "-a", "paperdiy",
                      "-w"], capture_output=True, text=True).stdout.strip()
if len(key) != 64:
    sys.exit("열쇠가 없다. tools/make_key.sh 를 먼저 돌린다")
# Cloudflare 는 파이썬 기본 이름(Python-urllib)을 403 으로 막는다(2026-12-03 확인). 기기와 같은 이름을 쓴다
UA = {"User-Agent": "PaperDeck-Memo/1 (send_test)"}
with urllib.request.urlopen(urllib.request.Request(base + "challenge", headers=UA), timeout=10) as r:
    nonce = json.load(r)["nonce"]
text = "notes-bridge 시험\n보낸 때 %s\n\t한 단계 아래\n- 글머리표" % time.strftime("%Y-%m-%d %H:%M:%S")
body = json.dumps({"n": n, "name": "%02d_notes" % n, "text": text}, ensure_ascii=False).encode()
req = urllib.request.Request(base + "memo", data=body, method="POST", headers={
    "User-Agent": UA["User-Agent"], "Content-Type": "application/json", "X-Memo-Nonce": nonce,
    "X-Memo-Sig": protocol.sign(bytes.fromhex(key), nonce, body)})
try:
    with urllib.request.urlopen(req, timeout=40) as r:
        print(r.status, r.read().decode())
except urllib.error.HTTPError as e:
    print(e.code, e.read().decode())
