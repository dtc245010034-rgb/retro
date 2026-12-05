#!/usr/bin/env bash
# Bien dich (va tuy chon nap) firmware Retro. Dung:
#   ./build.sh [build_dir]               chi bien dich
#   UPLOAD=/dev/ttyACM0 ./build.sh       bien dich roi nap (Windows: UPLOAD=COM5, chay trong Git Bash)
# Bien moi truong:
#   ARDUINO_CLI   duong dan arduino-cli (mac dinh: arduino-cli trong PATH, roi ban cai tren may Linux cua nguoi dung)
#   FQBN_PKG      goi core: "esp32" khi cai qua Boards Manager (mac dinh), "espressif" khi clone core vao ~/Arduino/hardware
#   FQBN_EXTRA    them tuy chon board, vd. ",DebugLevel=info"
# Can: core esp32 4.0.0, thu vien lvgl 9.6.0, ArduinoJson 7, Adafruit ST7735 + GFX + BusIO, DHT sensor library + Adafruit Unified Sensor.
# lv_conf.h nam trong src/, nap bang co bien dich (khong sua thu vien da cai). partitions.csv trong thu muc sketch.
# Zigbee chua dung o fw 0.4 nen khong bat ZigbeeMode (chang 8 se bat lai, xem spike_radio/build.sh trong git history).
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if [ -n "${ARDUINO_CLI:-}" ]; then CLI="$ARDUINO_CLI"
elif command -v arduino-cli >/dev/null 2>&1; then CLI="$(command -v arduino-cli)"
else CLI=/home/dog/esp32/tools/arduino-cli/arduino-cli; fi
OUT="${1:-${BUILD_DIR:-${TMPDIR:-/tmp}/retro_build}}"
FQBN="${FQBN_PKG:-esp32}:esp32:esp32c6:FlashSize=16M,PartitionScheme=custom${FQBN_EXTRA:-}"
FLAGS="-DLV_CONF_INCLUDE_SIMPLE -I$HERE/src"

"$CLI" compile --fqbn "$FQBN" --build-path "$OUT" --warnings default \
  --build-property "compiler.c.extra_flags=$FLAGS" \
  --build-property "compiler.cpp.extra_flags=$FLAGS" \
  ${CTAGS_DIR:+--build-property "runtime.tools.ctags.path=$CTAGS_DIR"} \
  "$HERE"

if [ -n "${UPLOAD:-}" ]; then
  "$CLI" upload --fqbn "$FQBN" --port "$UPLOAD" --input-dir "$OUT" "$HERE"
fi
