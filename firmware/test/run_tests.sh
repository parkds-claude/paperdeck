#!/bin/bash
# x4-memo 맥 시험. c++11 · c++17 두 번, 주소 · 정의되지 않은 동작 검사를 켠다.
set -euo pipefail
cd "$(dirname "$0")"
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT
SRC="x4_test.cpp ../main/canvas.cpp ../main/ladder.cpp ../main/view.cpp ../main/book.cpp ../main/wave.cpp ../main/hidmap.cpp ../main/keyin.cpp ../main/hotkey.cpp ../../hangul-memo/src/input/InputMethod.cpp ../../hangul-memo/src/input/KeyMap.cpp ../../hangul-memo/src/input/ReportDecoder.cpp ../../hangul-memo/src/hangul/HangulAutomaton.cpp ../../hangul-memo/src/font/BitmapFont.cpp"
fail=0
for std in c++11 c++17; do
  if g++ -std=$std -Wall -Wextra -Werror -fsanitize=address,undefined -g -I../main -I../../hangul-memo/src \
       $SRC -o "$OUT/x4_$std" && "$OUT/x4_$std" ../main/font/hmf26.bin ../main/font/hmf19.bin > "$OUT/log_$std" 2>&1; then
    echo "PASS  x4_test ($std)  $(tail -1 "$OUT/log_$std")"
  else
    echo "FAIL  x4_test ($std)"; cat "$OUT/log_$std" 2>/dev/null || true; fail=1
  fi
done
exit $fail
