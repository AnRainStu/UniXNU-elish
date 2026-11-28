#!/usr/bin/env bash
# Capture the XNU panic text by rebooting the stock kernel's ramoops reader.
#
# The panic screen now writes its text into the stock kernel's ramoops console
# zone (0xB0000000) and resets after a few seconds. This script waits for
# fastboot, boots the reader, copies LOG.BIN/STATUS.TXT from its USB disk and
# lets it restart into fastboot. No flashing, no photographs.
set -euo pipefail

READER=${READER:-/home/anrain/elishxnu/.cache/log-reader/elish-log-reader-early.img}
OUT=${OUT:-/home/anrain/elishxnu/measurements/panic-capture}
TIMEOUT=${TIMEOUT:-180}

mkdir -p "$OUT"
log() { printf '[capture] %s\n' "$*"; }

wait_fastboot() {
  local limit=$((SECONDS + TIMEOUT))
  while (( SECONDS < limit )); do
    if [ -n "$(fastboot devices 2>/dev/null)" ]; then return 0; fi
    sleep 2
  done
  return 1
}

wait_fastboot || { log "no fastboot device"; exit 1; }
log "booting ramoops reader"
fastboot boot "$READER"

# The reader binds a USB mass-storage LUN labelled PIPALOG; the init waits up
# to about a minute for the host to copy and eject.
limit=$((SECONDS + 120))
dev=""
while (( SECONDS < limit )); do
  dev=$(lsblk -rno NAME,LABEL 2>/dev/null | awk '$2=="PIPALOG"{print $1; exit}')
  [ -n "$dev" ] && break
  sleep 2
done
[ -n "$dev" ] || { log "reader disk not found"; exit 1; }
log "reader disk /dev/$dev"

mnt=$(mktemp -d)
if ! mountpoint -q "$mnt"; then
  udisksctl mount -b "/dev/$dev" --no-user-interaction >/dev/null 2>&1 || \
    udisksctl mount -b "/dev/$dev" >/dev/null
  mnt=$(lsblk -rno MOUNTPOINT "/dev/$dev" | head -1)
  [ -n "$mnt" ] || { log "mount failed"; exit 1; }
fi
cp "$mnt/LOG.BIN" "$OUT/LOG.BIN"
cp "$mnt/STATUS.TXT" "$OUT/STATUS.TXT"
sync
log "copied $(stat -c %s "$OUT/LOG.BIN") bytes of LOG.BIN"

# Eject: the reader sees the medium leave and restarts into fastboot.
udisksctl unmount -b "/dev/$dev" --no-user-interaction >/dev/null 2>&1 || umount "$mnt" || true
udisksctl power-off -b "/dev/$dev" --no-user-interaction >/dev/null 2>&1 || eject "/dev/$dev" || true

wait_fastboot || log "device did not return to fastboot yet"
log "done: $OUT"
