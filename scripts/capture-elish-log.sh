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
fastboot_target=(fastboot)
if [ -n "${ELISH_SERIAL:-}" ]; then fastboot_target+=(-s "$ELISH_SERIAL"); fi

mkdir -p "$OUT"
log() { printf '[capture] %s\n' "$*"; }

wait_fastboot() {
  local limit=$((SECONDS + TIMEOUT))
  while (( SECONDS < limit )); do
    if [ -n "${ELISH_SERIAL:-}" ]; then
      if timeout 4s "${fastboot_target[@]}" getvar product 2>&1 | grep -qx 'product: elish'; then return 0; fi
    elif [ -n "$(fastboot devices 2>/dev/null)" ]; then
      return 0
    fi
    sleep 2
  done
  return 1
}

wait_fastboot || { log "no fastboot device"; exit 1; }
log "booting ramoops reader"
"${fastboot_target[@]}" boot "$READER"

# The reader binds a USB mass-storage LUN labelled PIPALOG; the init waits up
# to about a minute for the host to copy and eject.
limit=$((SECONDS + 120))
dev=""
while (( SECONDS < limit )); do
  dev=$(lsblk -rno NAME,TYPE,LABEL 2>/dev/null | awk '
    $3 == "PIPALOG" && $2 == "part" { part = $1; exit }
    $3 == "PIPALOG" && $2 == "disk" { disk = $1 }
    END { print (part ? part : disk) }
  ')
  [ -n "$dev" ] && break
  sleep 2
done
[ -n "$dev" ] || { log "reader disk not found"; exit 1; }
log "reader disk /dev/$dev"

mnt=$(lsblk -rno MOUNTPOINT "/dev/$dev" | head -1)
if [ -z "$mnt" ]; then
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
disk=$(lsblk -dno PKNAME "/dev/$dev")
disk=${disk:-$dev}
udisksctl power-off -b "/dev/$disk" --no-user-interaction >/dev/null 2>&1 || eject "/dev/$disk" || true

wait_fastboot || log "device did not return to fastboot yet"
log "done: $OUT"
