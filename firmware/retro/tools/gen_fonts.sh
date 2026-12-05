#!/usr/bin/env bash
# Sinh src/fonts/ui_font_*.c bang lv_font_conv (cong cu chinh thuc cua LVGL, qua npx) tu Be Vietnam Pro (OFL).
# Tap ky tu = dung cai cleanText cho phep (tools/allowed_chars.cpp), nen chu nao qua duoc loc deu co glyph.
#   ui_font_11   co 11, Medium 500     ui_font_11b  co 11, SemiBold 600
#   ui_font_14   co 14, SemiBold 600   ui_font_28   co 28, Bold 700, chi "0-9 : . , - °"
# 4 bpp, khong nen (de doc va nhanh), co kerning. Chay lai khi doi tap ky tu hoac font.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
TTF="$ROOT/mockup/assets/fonts"
OUT="$HERE/../src/fonts"
mkdir -p "$OUT"
g++ -std=c++17 -Wall -Wextra -Werror -I"$HERE/../src" "$HERE/allowed_chars.cpp" "$HERE/../src/text.cpp" -o "${TMPDIR:-/tmp}/allowed_chars"
ALLOWED="$("${TMPDIR:-/tmp}/allowed_chars")"
DIGITS="0x30-0x39,0x3A,0x2E,0x2C,0x2D,0xB0"
conv() {  # ten ttf size range
  npx --yes lv_font_conv --font "$TTF/$2" -r "$4" --size "$3" --bpp 4 --format lvgl --no-compress \
      --lv-include lvgl.h --lv-font-name "$1" -o "$OUT/$1.c"
}
conv ui_font_11  BeVietnamPro-Medium.ttf   11 "$ALLOWED"
conv ui_font_11b BeVietnamPro-SemiBold.ttf 11 "$ALLOWED"
conv ui_font_14  BeVietnamPro-SemiBold.ttf 14 "$ALLOWED"
conv ui_font_28  BeVietnamPro-Bold.ttf     28 "$DIGITS"
cp "$TTF/OFL.txt" "$OUT/OFL.txt"
cat > "$OUT/ui_fonts.h" <<'H'
// Font cua dock (Be Vietnam Pro, giay phep OFL, xem OFL.txt). Sinh boi tools/gen_fonts.sh.
#pragma once
#include "lvgl.h"
#ifdef __cplusplus
extern "C" {
#endif
extern const lv_font_t ui_font_11;   // 11 px, 500
extern const lv_font_t ui_font_11b;  // 11 px, 600
extern const lv_font_t ui_font_14;   // 14 px, 600
extern const lv_font_t ui_font_28;   // 28 px, 700, chi 0-9 : . , - o
#ifdef __cplusplus
}
#endif
H
ls -l "$OUT"
