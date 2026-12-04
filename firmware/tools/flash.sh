#!/usr/bin/env bash
# Build PAPERDECK and flash it to the X4. Refuses unless this X4 has a whole backup (tools/backup.sh).
# The first flash replaces the stock firmware, bootloader and partition table. Undo: tools/restore.sh
# Usage: tools/flash.sh PORT
set -euo pipefail
PORT="${1:?Usage: tools/flash.sh PORT}"
cd "$(dirname "$0")/.."
. tools/common.sh
idf_env
MAC=$(chip_mac "$PORT")
[ -n "$MAC" ] || { echo "Could not reach the X4 on $PORT. Wake it (power button) and use a data cable."; exit 1; }
FOUND=$(find_backup "$MAC")
[ -n "$FOUND" ] || { echo "No whole backup of this X4 ($MAC) in backups/. Run tools/backup.sh $PORT first."; exit 1; }
echo "Backup found: $FOUND"
idf.py -p "$PORT" -b "$BAUD" flash
echo "Done. Logs: idf.py -p $PORT monitor (quit with Ctrl+])"
