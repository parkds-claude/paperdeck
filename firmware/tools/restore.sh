#!/usr/bin/env bash
# Write a 16 MB backup back to the X4 (returns it to the firmware it had when backed up).
# Usage: tools/restore.sh PORT backups/x4-<MAC>-<date>.bin
set -euo pipefail
PORT="${1:?Usage: tools/restore.sh PORT BACKUP}"
FILE="${2:?Usage: tools/restore.sh PORT BACKUP}"
cd "$(dirname "$0")/.."
. tools/common.sh
idf_env
backup_ok "$FILE" || { echo "This backup is not whole (size or sha256): $FILE"; exit 1; }
MAC=$(chip_mac "$PORT")
[ -n "$MAC" ] || { echo "Could not reach the X4 on $PORT. Wake it (power button)."; exit 1; }
case "$(basename "$FILE")" in
  x4-"$MAC"-*) ;;
  *) echo "This backup belongs to another X4, not $MAC: $FILE"; exit 1 ;;
esac
python -m esptool --port "$PORT" --baud "$BAUD" write_flash 0 "$FILE"
echo "Restored."
