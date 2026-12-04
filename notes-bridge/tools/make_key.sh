#!/usr/bin/env bash
# 메모 앱 보내기 열쇠를 만든다. 맥 키체인과 기기 머리 파일(git 밖)에 같은 값을 둔다.
# 값은 화면에 보이지 않는다. 키체인에 이미 있으면 머리 파일만 다시 만든다.
# 사용법: tools/make_key.sh
set -euo pipefail
cd "$(dirname "$0")/.."
SVC=paperdeck.notes-bridge
ACC=paperdiy
HDR=../shared/NotesSecret.h
if security find-generic-password -s "$SVC" -a "$ACC" > /dev/null 2>&1; then
  echo "키체인에 열쇠가 이미 있다. 머리 파일만 다시 만든다."
else
  # -U 를 쓰지 않는다: 있던 항목을 고쳐 쓰면 허용 목록이 지워져 암호 창이 뜬다(2026-11-11 사고)
  security add-generic-password -s "$SVC" -a "$ACC" -w "$(openssl rand -hex 32)"
  echo "키체인에 열쇠를 넣었다: $SVC / $ACC"
fi
umask 077
security find-generic-password -s "$SVC" -a "$ACC" -w | python3 -c '
import sys
h = sys.stdin.read().strip()
assert len(h) == 64, "열쇠 길이가 틀렸다"
b = ", ".join("0x" + h[i:i + 2] for i in range(0, 64, 2))
print("#pragma once")
print("// 메모 앱 보내기 열쇠(맥 notes-bridge 와 같다). git 에 올리지 않는다.")
print("// 만든 것: notes-bridge/tools/make_key.sh")
print("#include <cstdint>")
print("namespace notessecret {")
print("static const uint8_t KEY[32] = {" + b + "};")
print("}  // namespace notessecret")
' > "$HDR"
chmod 600 "$HDR"
# 빌드는 새로 생긴 머리 파일을 모른다(__has_include). 쓰는 파일을 건드려 다시 컴파일하게 한다.
touch ../shared/wifi_sync.cpp
echo "머리 파일: $HDR (git 밖). 펌웨어를 다시 빌드해 구우십시오."
