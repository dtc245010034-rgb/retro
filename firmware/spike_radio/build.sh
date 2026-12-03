#!/usr/bin/env bash
# Bien dich (va tuy chon nap) spike_radio. Dung:
#   ./build.sh [build_dir]            chi bien dich
#   UPLOAD=/dev/ttyACM0 ./build.sh    bien dich roi nap qua arduino-cli upload
#   DISABLE="ble zb" ./build.sh       tat tung phan de do to hop (ble | zb | lvgl | wifi)
#   FQBN_EXTRA=",DebugLevel=info" ./build.sh   them tuy chon board (vd. log core) vao FQBN
# lv_conf.h nam trong thu muc sketch, nap bang co bien dich (khong sua thu vien da cai).
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CLI="${ARDUINO_CLI:-/home/dog/esp32/tools/arduino-cli/arduino-cli}"
OUT="${1:-${BUILD_DIR:-/tmp/spike_radio_build}}"
FQBN="esp32:esp32:esp32c6:ZigbeeMode=zczr,FlashSize=16M,PartitionScheme=custom${FQBN_EXTRA:-}"

DEFS=""
for d in ${DISABLE:-}; do
  case "$d" in
    ble)  DEFS="$DEFS -DSPIKE_BLE=0" ;;
    zb)   DEFS="$DEFS -DSPIKE_ZB=0" ;;
    lvgl) DEFS="$DEFS -DSPIKE_LVGL=0" ;;
    wifi) DEFS="$DEFS -DSPIKE_WIFI=0" ;;
    *) echo "DISABLE khong hop le: $d" >&2; exit 2 ;;
  esac
done
FLAGS="-DLV_CONF_INCLUDE_SIMPLE -I$HERE$DEFS"

"$CLI" compile --fqbn "$FQBN" --build-path "$OUT" \
  --build-property "compiler.c.extra_flags=$FLAGS" \
  --build-property "compiler.cpp.extra_flags=$FLAGS" \
  "$HERE"

if [ -n "${UPLOAD:-}" ]; then
  "$CLI" upload --fqbn "$FQBN" --port "$UPLOAD" --input-dir "$OUT" "$HERE"
fi
