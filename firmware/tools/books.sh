#!/usr/bin/env bash
# Put EPUB books into the X4's books area (1 MB). Memos and firmware are not touched.
#   1. EPUB to text (tools/epub2txt.py)
#   2. Lay out the lines with the X4's own font and page size (tools/bookpack.cpp, format in main/book.h)
#   3. Write only the books partition (ESP-IDF parttool)
# Every load replaces all books. Only load books you have the right to copy.
# Usage: tools/books.sh PORT book1.epub [book2.epub ...]
set -euo pipefail
PORT="${1:?Usage: tools/books.sh PORT book1.epub [book2.epub ...]}"
shift
[ $# -ge 1 ] || { echo "Give at least one EPUB."; exit 1; }
cd "$(dirname "$0")/.."
. tools/common.sh
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

g++ -std=c++17 -O2 -Wall -Wextra -Werror -Imain -I../hangul-memo/src \
  tools/bookpack.cpp main/book.cpp main/view.cpp main/canvas.cpp ../hangul-memo/src/font/BitmapFont.cpp \
  -o "$WORK/bookpack"
TXT=()
i=0
for f in "$@"; do
  i=$((i + 1))
  python3 -I tools/epub2txt.py "$f" "$WORK/$i.txt"
  TXT+=("$WORK/$i.txt")
done
SIZE=$(awk -F, '$1 ~ /^books/ {gsub(/ /, "", $5); print $5}' partitions.csv)
[ -n "$SIZE" ] || { echo "partitions.csv has no books partition."; exit 1; }
"$WORK/bookpack" main/font/hmf26.bin "$WORK/books.bin" "$SIZE" "${TXT[@]}"

idf_env
MAC=$(chip_mac "$PORT")
[ -n "$MAC" ] || { echo "Could not reach the X4 on $PORT. Wake it (power button)."; exit 1; }
[ -n "$(find_backup "$MAC")" ] || { echo "No whole backup of this X4 ($MAC). Not writing to it."; exit 1; }
python "$IDF_PATH/components/partition_table/parttool.py" --port "$PORT" \
  write_partition --partition-name books --input "$WORK/books.bin"
echo "Books loaded. Restart the X4 and press Back to read."
