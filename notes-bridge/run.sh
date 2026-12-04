#!/bin/bash
# notes-bridge 를 띄운다(launchd 가 부른다). 맥 기본 파이썬, 표준 라이브러리만 쓴다.
# 처음 한 번은 맥 화면에서 메모 앱 제어 허락을 눌러야 한다.
cd "$(dirname "$0")" || exit 1
exec /usr/bin/python3 -m bridge.server
