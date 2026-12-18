#!/usr/bin/env bash
# Bien dich (va tuy chon nap) firmware cong tac ESP-NOW cho ESP32-C6 Super Mini (VID USB 303a). Dung:
#   ./build.sh [build_dir]            chi bien dich
#   UPLOAD=/dev/ttyACM1 ./build.sh    bien dich roi nap; tu kiem VID 303a truoc, dock (VID 1a86) khong bao gio duoc nap
# Dinh dang goi tin dung chung voi dock: thay vi viet lai, script dung mot thu muc sketch tam
# ($OUT/sketch/node_espnow) va chep vao do node_espnow.ino, espn.h cung espnmsg.h/.cpp tu firmware/retro/src.
# Chon chep (khong dung #include "../retro/src/..."): Arduino chi bien dich file nam trong thu muc sketch,
# nen espnmsg.cpp phai o do; chep luc build thi khong co ban sao nao trong git de lech nhau.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SRC="$HERE/../retro/src"
if [ -n "${ARDUINO_CLI:-}" ]; then CLI="$ARDUINO_CLI"
elif command -v arduino-cli >/dev/null 2>&1; then CLI="$(command -v arduino-cli)"
else CLI=/home/dog/esp32/tools/arduino-cli/arduino-cli; fi
OUT="${1:-${BUILD_DIR:-${TMPDIR:-/tmp}/node_espnow_build}}"
FQBN="${FQBN_PKG:-esp32}:esp32:esp32c6:FlashSize=4M,CDCOnBoot=cdc,PartitionScheme=default"

# Kiem VID truoc khi lam gi khac neu se nap.
if [ -n "${UPLOAD:-}" ]; then
  VID="$(udevadm info -q property -n "$UPLOAD" 2>/dev/null | sed -n 's/^ID_VENDOR_ID=//p' | head -n1 || true)"
  if [ "$VID" != "303a" ]; then
    echo "TU CHOI: $UPLOAD co VID '${VID:-khong ro}', can 303a (Super Mini). Dock (1a86) khong duoc nap firmware nay." >&2
    exit 1
  fi
fi

SK="$OUT/sketch/node_espnow"
rm -rf "$OUT/sketch"; mkdir -p "$SK"
cp "$HERE/node_espnow.ino" "$HERE/espn.h" "$SRC/espnmsg.h" "$SRC/espnmsg.cpp" "$SK/"

"$CLI" compile --fqbn "$FQBN" --build-path "$OUT/build" --warnings default "$SK"

if [ -n "${UPLOAD:-}" ]; then
  "$CLI" upload --fqbn "$FQBN" --port "$UPLOAD" --input-dir "$OUT/build" "$SK"
fi
