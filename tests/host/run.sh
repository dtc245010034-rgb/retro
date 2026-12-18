#!/usr/bin/env bash
# Chay test host cho firmware/retro.
#   bash tests/host/run.sh          chay het (nhanh roi render)
#   bash tests/host/run.sh fast     chi test nhanh (test_*.cpp: model, text, settings, keys, proto, clock, weather), khong can LVGL
# Can: LVGL 9.6.0 o $LVGL_DIR va ArduinoJson 7 o $ARDUINOJSON_DIR (mac dinh ~/Arduino/libraries/...).
#   bash tests/host/run.sh render   chi test dung anh LVGL (render.cpp), xuat PNG ra tests/host/out/
# Moi test co danh sach nguon rieng (ham sources_for): file chi chay tren board (Arduino) khong bao gio vao build host.
# g++ -std=c++17 -Wall -Wextra -Werror: canh bao la loi. LVGL 9.6.0 (thu vien Arduino da cai) bien dich o -O1, luu doi tuong de lan sau nhanh.
set -euo pipefail
cd "$(dirname "$0")/../.."
SRC=firmware/retro/src
OUT="${TMPDIR:-/tmp}/retro_host_tests"
LVGL="${LVGL_DIR:-$HOME/Arduino/libraries/lvgl}"
AJSON="${ARDUINOJSON_DIR:-$HOME/Arduino/libraries/ArduinoJson}"   # thu vien Arduino da cai (chi header), cho test_proto
MODE="${1:-all}"
mkdir -p "$OUT"

# Nguon (trong $SRC) cua tung test. Them test moi thi them mot dong o day.
sources_for() {
  case "$1" in
    test_text)  echo "text.cpp" ;;
    test_model) echo "model.cpp text.cpp clock.cpp uiact.cpp wifimgr.cpp" ;;
    test_settings) echo "settings.cpp text.cpp" ;;
    test_weather) echo "weather.cpp" ;;
    test_rv) echo "rv.cpp" ;;
    test_imgstore) echo "imgstore.cpp rv.cpp text.cpp" ;;
    test_idleplay) echo "idleplay.cpp imgstore.cpp rv.cpp text.cpp" ;;
    test_dht11) echo "dht11.cpp" ;;
    test_keys) echo "keys.cpp" ;;
    test_wifimgr) echo "wifimgr.cpp" ;;
    test_clock) echo "clock.cpp model.cpp text.cpp" ;;
    test_blelink) echo "blelink.cpp proto.cpp settings.cpp model.cpp text.cpp wifimgr.cpp clock.cpp imgstore.cpp rv.cpp" ;;
    test_proto) echo "blelink.cpp proto.cpp settings.cpp model.cpp text.cpp wifimgr.cpp clock.cpp imgstore.cpp rv.cpp" ;;
    test_espnmsg) echo "espnmsg.cpp" ;;
    test_devices) echo "devices.cpp" ;;
    *) echo "khong co danh sach nguon cho test: $1 (them vao sources_for trong tests/host/run.sh)" >&2; return 1 ;;
  esac
}

run_fast() {
  for t in tests/host/test_*.cpp; do
    local name; name="$(basename "$t" .cpp)"
    local srcs=() s
    for s in $(sources_for "$name"); do srcs+=("$SRC/$s"); done
    g++ -std=c++17 -Wall -Wextra -Werror -I"$SRC" -isystem "$AJSON/src" "$t" "${srcs[@]}" -o "$OUT/$name"
    "$OUT/$name"
  done
}

build_lvgl() {
  local obj="$OUT/lvgl_obj" stamp="$OUT/lvgl_obj/.stamp"
  mkdir -p "$obj"
  local flags="-O1 -w -DLV_CONF_INCLUDE_SIMPLE -I$SRC -I$LVGL"
  # lam lai toan bo khi lv_conf.h hoac thu vien doi
  local key; key="$(cat "$SRC/lv_conf.h" "$LVGL/library.properties" | md5sum | cut -d' ' -f1)"
  if [ ! -f "$stamp" ] || [ "$(cat "$stamp")" != "$key" ]; then rm -f "$obj"/*.o; fi
  find "$LVGL/src" -name '*.c' | sed "s|^$LVGL/||" | while read -r f; do echo "$f"; done > "$OUT/lvgl_files.txt"
  # moi file .c -> mot .o (ten phang), chi bien dich cai chua co
  cat "$OUT/lvgl_files.txt" | xargs -P "$(nproc)" -I{} bash -c '
    f="$1"; o="'"$obj"'/$(echo "$f" | tr / _).o"
    [ -f "$o" ] || gcc -c '"$flags"' "'"$LVGL"'/$f" -o "$o"' _ {}
  echo "$key" > "$stamp"
}

run_render() {
  build_lvgl
  local appobj="$OUT/app_obj"; mkdir -p "$appobj"
  local cflags="-O1 -DLV_CONF_INCLUDE_SIMPLE -I$SRC -I$LVGL"
  local o=()
  # font va icon la ma sinh tu dong: bien dich o che do khong canh bao
  local c
  for c in $SRC/fonts/*.c $SRC/icons.c; do
    gcc -c $cflags -w "$c" -o "$appobj/$(basename "$c").o"; o+=("$appobj/$(basename "$c").o")
  done
  mkdir -p tests/host/out
  g++ -std=c++17 -O1 -Wall -Wextra -Werror -DLV_CONF_INCLUDE_SIMPLE -I"$SRC" -isystem "$LVGL" -isystem "$AJSON/src" \
      tests/host/render.cpp "$SRC/ui.cpp" "$SRC/idleplay.cpp" "$SRC/imgstore.cpp" "$SRC/rv.cpp" "$SRC/theme.cpp" "$SRC/model.cpp" "$SRC/text.cpp" "$SRC/clock.cpp" \
      "${o[@]}" "$OUT"/lvgl_obj/*.o -lm -o "$OUT/render"
  "$OUT/render" tests/host/out
}

case "$MODE" in
  fast) run_fast ;;
  render) run_render ;;
  all) run_fast; run_render ;;
  *) echo "dung: run.sh [fast|render|all]" >&2; exit 2 ;;
esac
echo "TAT CA TEST DAT ($MODE)"
