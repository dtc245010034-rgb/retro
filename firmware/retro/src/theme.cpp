#include "theme.h"
#include "fonts/ui_fonts.h"

#define C(h) LV_COLOR_MAKE((h >> 16) & 0xFF, (h >> 8) & 0xFF, h & 0xFF)
// Nguyen van THEMES cua ui_demo/ui_demo.html (khong doi mau).
const Theme kThemes[kThemeCount] = {
    {"Rêu đêm", C(0x1f2a1c), C(0x2c3a27), C(0xEDE6D3), C(0xB5CFA0), C(0x7FA66A), C(0xD9D0B8), C(0x6f7d62), C(0xE8A25C), C(0x3a4b33), C(0x46503f)},
    {"Kem sáng", C(0xEDE6D3), C(0xD9D0B8), C(0x2f3a29), C(0x4f7a3e), C(0x7FA66A), C(0x4a4536), C(0x8a836c), C(0xc4652a), C(0xc9dcb8), C(0xbfb699)},
    {"Hoàng hôn", C(0x2a1f1c), C(0x3a2b26), C(0xF2E3CF), C(0xE8B07A), C(0xB5CFA0), C(0xE0CBB0), C(0x80695c), C(0xF08A5D), C(0x4d3830), C(0x5a463d)},
};

const Theme& themeAt(int i) { return kThemes[i < 0 || i >= kThemeCount ? 0 : i]; }

const lv_font_t* fontOf(Fnt f) {
  switch (f) {
    case Fnt::S11: return &ui_font_11;
    case Fnt::S11B: return &ui_font_11b;
    case Fnt::S14: return &ui_font_14;
    default: return &ui_font_28;
  }
}

int lineHeight(Fnt f) { return (int)fontOf(f)->line_height; }

int topOffset(Fnt f) {
  // duong co so CSS (tinh tu dau dong CSS): 11 px -> 11, 14 px -> 14, 28 px -> 26
  const int css = f == Fnt::S14 ? 14 : f == Fnt::S28 ? 26 : 11;
  const lv_font_t* ft = fontOf(f);
  return css - (int)(ft->line_height - ft->base_line);
}

static lv_style_t g_rect, g_label;
static bool g_init = false;

void themeApply(const Theme&) {
  if (!g_init) {
    lv_style_init(&g_rect);
    lv_style_set_bg_opa(&g_rect, LV_OPA_TRANSP);
    lv_style_set_border_width(&g_rect, 0);
    lv_style_set_outline_width(&g_rect, 0);
    lv_style_set_shadow_width(&g_rect, 0);
    lv_style_set_pad_all(&g_rect, 0);
    lv_style_set_radius(&g_rect, 0);
    lv_style_init(&g_label);
    lv_style_set_pad_all(&g_label, 0);
    lv_style_set_bg_opa(&g_label, LV_OPA_TRANSP);
    g_init = true;
  }
}

const lv_style_t* styleRect() { return &g_rect; }
const lv_style_t* styleLabel() { return &g_label; }
