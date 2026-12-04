#!/usr/bin/env bash
# 호스트 단위 시험. ESP32 없이 맥에서 돈다.
# C++11(ESP32 옛 도구)과 C++17 두 번 빌드하고, 주소 · 정의되지 않은 동작 검사도 켠다.
set -euo pipefail
cd "$(dirname "$0")/.."
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT

SRC=$(ls src/*/*.cpp)
# 글꼴 시험용 작은 글꼴(ASCII + 한글 몇 자 + □). 만들 수 없으면(Pillow · Noto 글꼴 없음) 넣어 둔 것을 쓴다.
if python3 -I tools/make_font.py --out "$OUT/test_font.bin" --groups ascii,hangul-sample > /dev/null 2>&1; then
  export HMF_TEST_FONT="$OUT/test_font.bin"
else
  echo "알림: 시험 글꼴을 만들지 못해 test/data/test_font.bin 을 쓴다"
  export HMF_TEST_FONT="$PWD/test/data/test_font.bin"
fi
FAIL=0
for STD in c++11 c++17; do
  for T in test/*_test.cpp; do
    NAME=$(basename "$T" .cpp)
    g++ -std=$STD -Wall -Wextra -Werror -O1 -g \
        -fsanitize=address,undefined -fno-sanitize-recover=all \
        -I src "$T" $SRC -o "$OUT/$NAME-$STD"
    if "$OUT/$NAME-$STD" > "$OUT/$NAME-$STD.log" 2>&1; then
      echo "PASS  $NAME ($STD)  $(tail -1 "$OUT/$NAME-$STD.log")"
    else
      echo "FAIL  $NAME ($STD)"
      grep -E "FAIL|ERROR|runtime error" "$OUT/$NAME-$STD.log" | head -20
      FAIL=1
    fi
  done
done
exit $FAIL
