#!/usr/bin/env bash
# Save the X4's whole 16 MB flash (its current firmware) to backups/x4-<MAC>-<date>.bin with a .sha256.
# Do this once before the first flash. tools/restore.sh puts it back.
# Usage: tools/backup.sh PORT
set -euo pipefail
PORT="${1:?Usage: tools/backup.sh PORT   (for example /dev/cu.usbmodemXXXX, /dev/ttyACM0, COM5)}"
cd "$(dirname "$0")/.."
. tools/common.sh
idf_env
MAC=$(chip_mac "$PORT")
[ -n "$MAC" ] || { echo "Could not reach the X4 on $PORT. Wake it (power button) and use a data cable."; exit 1; }
mkdir -p backups
OUT="backups/x4-$MAC-$(date +%Y%m%d-%H%M).bin"
echo "Reading 16 MB into $OUT. This is slow (it can take tens of minutes). Keep the cable in."
python -m esptool --port "$PORT" --baud "$BAUD" read_flash 0 "$FLASH_BYTES" "$OUT"
python3 -c 'import hashlib,sys,os; f=sys.argv[1]; h=hashlib.sha256(open(f,"rb").read()).hexdigest(); open(f+".sha256","w").write(f"{h}  {os.path.basename(f)}\n")' "$OUT"
backup_ok "$OUT" || { echo "The backup is not whole. Try again."; exit 1; }
echo "Saved $OUT (and $OUT.sha256). Keep a copy somewhere safe."
