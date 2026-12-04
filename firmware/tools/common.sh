# Shared by the tools in this folder. Not run directly.
IDF_PATH="${IDF_PATH:-$HOME/esp/esp-idf}"
# The X4 talks over the chip's USB-Serial/JTAG, so the baud rate does not matter.
# Changing it has broken long reads before, so it stays at 115200.
BAUD=115200
FLASH_BYTES=16777216

# Load ESP-IDF unless it is already loaded (idf.py on PATH).
idf_env() {
  if ! command -v idf.py > /dev/null 2>&1; then
    # shellcheck disable=SC1091
    . "$IDF_PATH/export.sh" > /dev/null 2>&1 || true
  fi
  command -v idf.py > /dev/null 2>&1 || { echo "Could not load ESP-IDF from $IDF_PATH. Set IDF_PATH or run its export.sh first."; exit 1; }
}

# The chip's MAC (12 hex digits), or nothing if the X4 is asleep or not connected.
chip_mac() {
  local out
  out=$(python -m esptool --port "$1" read_mac 2>/dev/null || true)
  awk '/^MAC:/ && !m {print $2; m=1}' <<< "$out" | tr -d ':' | tr 'a-f' 'A-F'
}

# A backup is whole: 16 MB and matching its .sha256 file.
backup_ok() {
  local f="$1"
  [ -f "$f" ] && [ -f "$f.sha256" ] || return 1
  [ "$(wc -c < "$f" | tr -d ' ')" = "$FLASH_BYTES" ] || return 1
  python3 - "$f" <<'PY'
import hashlib, sys
f = sys.argv[1]
want = open(f + ".sha256").read().split()[0]
h = hashlib.sha256()
with open(f, "rb") as fh:
    for chunk in iter(lambda: fh.read(1 << 20), b""):
        h.update(chunk)
sys.exit(0 if h.hexdigest() == want else 1)
PY
}

# Find a whole backup of this X4 (by MAC). Prints its path, or nothing.
find_backup() {
  local f
  for f in backups/x4-"$1"-*.bin; do
    if backup_ok "$f"; then echo "$f"; return; fi
  done
}
