// Bang mau cua dock (3 bo, sao nguyen tu THEMES trong ui_demo/ui_demo.html) va font theo cap chu.
#pragma once
#include <cstdint>
#include "lvgl.h"

struct Theme {
  const char* name;
  lv_color_t bg, panel, cream, moss, leaf, sand, dim, warn, sel, off;
};

constexpr int kThemeCount = 3;
extern const Theme kThemes[kThemeCount];
const Theme& themeAt(int i);  // chi so ngoai khoang thi tra bo 0

// Cap chu: 11 thuong (500), 11 dam (600), 14 dam (600), 28 so lon (700, chi 0-9 : . , - o).
enum class Fnt : uint8_t { S11, S11B, S14, S28 };
const lv_font_t* fontOf(Fnt f);
// Mockup dat dong chu theo hop dong dong CSS (cao 14/18/32); font LVGL co dong cao hon de du cho dau xep chong.
// topOffset = (duong co so trong CSS) - (line_height - base_line cua font): cong vao y cua mockup de ra y cua label.
int topOffset(Fnt f);
// Chieu cao khung label (= line_height cua font).
int lineHeight(Fnt f);

// Hinh dang chung: o tron goc, o chon, thanh cuon. Moi lan doi bo mau goi themeApply().
void themeApply(const Theme& t);
const lv_style_t* styleRect();   // nen trong suot, khong vien, khong le, khong cuon
const lv_style_t* styleLabel();  // le 0, khong nen
