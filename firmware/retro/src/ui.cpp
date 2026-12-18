// Giao dien LVGL cua dock Retro: dung theo mockup/dock.html (da duyet). Moi thu dat theo toa do co dinh:
// o co kich thuoc co dinh, chu dai tu cat "..." hoac chay vong (ten app), noi dung thong bao xuong dong va cuon.
#include "ui.h"
#include "idleplay.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>

#include "fonts/ui_fonts.h"
#include "icons.h"
#include "text.h"
#include "theme.h"

namespace {

const int kW = 160, kH = 128;
const int kLine = 20;         // dong cua chi tiet thong bao cao 20 px
const int kDetailLines = 3;   // cua so chi tiet hien 3 dong
const int kDetailX = 12, kDetailY = 40, kDetailW = 142;

enum class Mode { Clip, Dots, Marquee };
enum class Al { Left, Center, Right };

struct UiState {
  lv_obj_t* scr = nullptr;
  uint32_t sig = 0;
  bool built = false;
  lv_obj_t* canvas = nullptr;  // man cho co anh: canvas tro vao bo dem cua IdlePlayer
  uint32_t seq = 0;
  const Theme* th = nullptr;
  // gio tren anh man cho: nen mo + chu, doi mau theo do sang vung anh duoi no moi khung
  lv_obj_t* clkBg = nullptr;
  lv_obj_t* clkLab[2] = {nullptr, nullptr};
  int clkX = 0, clkY = 0, clkW = 0, clkH = 0;
  int clkBright = -1;  // -1 chua ve, 0 nen toi (chu trang), 1 nen sang (chu den)
} g;

// ---------------------------------------------------------------- dung widget
lv_obj_t* rect(lv_obj_t* p, int x, int y, int w, int h, lv_color_t c, int radius) {
  lv_obj_t* o = lv_obj_create(p);
  lv_obj_remove_style_all(o);
  lv_obj_add_style(o, styleRect(), 0);
  lv_obj_set_scrollable(o, false);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_set_style_bg_color(o, c, 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(o, radius, 0);
  return o;
}

// Dong chu tai (x, y) cua mockup (y = dau dong CSS), rong w. Khung label cao dung line_height cua font.
lv_obj_t* lab(lv_obj_t* p, int x, int y, int w, Fnt f, lv_color_t c, const std::string& s, Mode m = Mode::Dots, Al a = Al::Left) {
  lv_obj_t* l = lv_label_create(p);
  lv_obj_remove_style_all(l);
  lv_obj_add_style(l, styleLabel(), 0);
  lv_obj_set_style_text_font(l, fontOf(f), 0);
  lv_obj_set_style_text_color(l, c, 0);
  lv_obj_set_style_text_align(l, a == Al::Center ? LV_TEXT_ALIGN_CENTER : a == Al::Right ? LV_TEXT_ALIGN_RIGHT : LV_TEXT_ALIGN_LEFT, 0);
  lv_label_set_long_mode(l, m == Mode::Clip ? LV_LABEL_LONG_MODE_CLIP : m == Mode::Dots ? LV_LABEL_LONG_MODE_DOTS : LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
  lv_obj_set_pos(l, x, y + topOffset(f));
  lv_obj_set_size(l, w, lineHeight(f));
  lv_label_set_text(l, s.c_str());
  return l;
}

int textW(Fnt f, const std::string& s) {
  lv_point_t sz;
  lv_text_get_size(&sz, s.c_str(), fontOf(f), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  return sz.x;
}

lv_obj_t* ico(lv_obj_t* p, const lv_image_dsc_t* d, int x, int y, lv_color_t c) {
  lv_obj_t* o = lv_image_create(p);
  lv_obj_remove_style_all(o);
  lv_image_set_src(o, d);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_style_image_recolor(o, c, 0);
  lv_obj_set_style_image_recolor_opa(o, LV_OPA_COVER, 0);
  return o;
}
// Icon dat theo tam (cx, cy).
lv_obj_t* icoC(lv_obj_t* p, const lv_image_dsc_t* d, int cx, int cy, lv_color_t c) {
  return ico(p, d, cx - (int)d->header.w / 2, cy - (int)d->header.h / 2, c);
}

// ---------------------------------------------------------------- dinh dang chu
std::string fmt(const char* f, ...) __attribute__((format(printf, 1, 2)));
std::string fmt(const char* f, ...) {
  char b[160];
  va_list ap;
  va_start(ap, f);
  vsnprintf(b, sizeof b, f, ap);
  va_end(ap);
  return b;
}

std::string dec1(float v) {  // 27.1 -> "27,1"
  std::string s = fmt("%.1f", (double)v);
  if (s == "-0.0") s = "0.0";
  for (char& c : s) if (c == '.') c = ',';
  return s;
}

std::string clockText(const Model& m) {
  if (m.env.minutes < 0) return "--:--";
  int h = (m.env.minutes / 60) % 24, mi = m.env.minutes % 60;
  if (m.cfg.clock == 0) return fmt("%02d:%02d", h, mi);
  return fmt("%d:%02d %s", h % 12 == 0 ? 12 : h % 12, mi, h < 12 ? "SA" : "CH");
}

std::string noteTime(uint32_t at) {  // at = phut trong ngay luc nhan; >= 1440 thi khong co gio
  return at < 1440 ? fmt("%02u:%02u", at / 60, at % 60) : "";
}

// Mot dong tu thong bao de hien trong danh sach: xuong dong thanh dau cach, cat bot cho nhe (khong cat giua UTF-8).
std::string oneLine(const std::string& s, size_t maxChars) {
  std::string o;
  size_t n = 0;
  for (size_t i = 0; i < s.size() && n < maxChars;) {
    unsigned char b = s[i];
    int len = b < 0x80 ? 1 : b < 0xE0 ? 2 : b < 0xF0 ? 3 : 4;
    if (b == '\n') o += ' ';
    else o.append(s, i, len);
    i += len;
    ++n;
  }
  return o;
}

// ---------------------------------------------------------------- khung chung
void dots(lv_obj_t* p, const Theme& t, int active) {
  const int n = 5, w = 6, gap = 5, tot = n * w + (n - 1) * gap, x0 = 80 - tot / 2;
  for (int i = 0; i < n; ++i) rect(p, x0 + i * (w + gap), 124, w, 3, i == active ? t.moss : t.off, 1);
}

void scrollbar(lv_obj_t* p, const Theme& t, int y, int h, int total, int vis, int start) {
  int th = (int)lroundf((float)h * vis / total);
  if (th < 8) th = 8;
  int ty = y + (total > vis ? (int)lroundf((float)(h - th) * start / (total - vis)) : 0);
  rect(p, 157, y, 2, h, t.off, 1);
  rect(p, 157, ty, 2, th, t.moss, 1);
}

void signalBars(lv_obj_t* p, int x, int y, int n, lv_color_t on, lv_color_t off) {
  for (int i = 0; i < 3; ++i) {  // 3 vach, khop barsFromRssi 0..3: song manh thi day vach
    int h = 3 + i * 3;
    rect(p, x + 2 + i * 4, y + 9 - h, 3, h, i < n ? on : off, 0);
  }
}

const char* titleOf(Page p) {
  switch (p) {
    case Page::Home: return "Retro";
    case Page::Weather: return "Thời tiết";
    case Page::Notify: return "Thông báo";
    case Page::Devices: return "Thiết bị";
    default: return "Cài đặt";
  }
}

void header(lv_obj_t* p, const Theme& t, const Model& m, bool back) {
  rect(p, 0, 0, kW, 18, t.panel, 0);
  if (back) ico(p, &icon_back, 12, 3, t.moss); else ico(p, &icon_leaf, 12, 4, t.moss);
  std::string clk = clockText(m);
  int cw = textW(Fnt::S11B, clk);
  int cx = 156 - cw;
  bool up = m.env.wifi;
  int wx = cx - 6 - 14;
  // Song Wi-Fi ngay tren thanh tren: vach song (yeu thi mau canh bao), mat mang thi bieu tuong gach.
  if (up) signalBars(p, wx + 1, 4, m.env.bars, m.env.bars >= 2 ? t.moss : t.warn, t.off);
  else ico(p, &icon_wifix, wx, 3, t.warn);
  lab(p, cx, 2, cw + 1, Fnt::S11B, t.cream, clk, Mode::Clip);
  lab(p, 26, 2, wx - 6 - 26, Fnt::S11B, t.cream, m.page == Page::Settings && m.inside && m.sub == 1 ? "Wi-Fi" : m.page == Page::Settings && m.inside && m.sub == 2 ? "Ảnh điện thoại" : titleOf(m.page), Mode::Dots);
}

lv_obj_t* wxIcon(lv_obj_t* p, WxIcon i, int cx, int cy, lv_color_t c) {
  const lv_image_dsc_t* d = i == WxIcon::Sun ? &icon_sun : i == WxIcon::Part ? &icon_part : i == WxIcon::Cloud ? &icon_cloud : &icon_rain;
  return icoC(p, d, cx, cy, c);
}

// ---------------------------------------------------------------- Trang chu
void pageHome(lv_obj_t* p, const Theme& t, const Model& m) {
  const Env& e = m.env;
  const bool dht = !std::isnan(m.temp);
  const bool hok = !std::isnan(m.hum);
  rect(p, 12, 21, 92, 56, t.panel, 6);
  lab(p, 16, 24, 84, Fnt::S11B, dht ? t.sand : t.warn, dht ? "Trong phòng" : "Cảm biến lỗi");
  std::string tmp = dht ? dec1(m.temp + m.cfg.tempOffset) : "--";
  int tw = textW(Fnt::S28, tmp);
  lab(p, 16, 38, tw + 2, Fnt::S28, t.cream, tmp, Mode::Clip);
  if (dht) lab(p, 16 + tw + 3, 45, 19, Fnt::S14, t.moss, "°C", Mode::Clip);

  rect(p, 107, 21, 49, 56, t.panel, 6);  // o phai chi con do am (song Wi-Fi da len thanh tren)
  ico(p, &icon_drop, 111, 26, t.moss);
  lab(p, 122, 24, 32, Fnt::S11B, t.sand, "Ẩm %", Mode::Clip);  // don vi o nhan: so 28 px moi vua o 49 px
  {
    const std::string num = hok ? fmt("%d", (int)lroundf(m.hum)) : "--";
    const int vw = textW(Fnt::S28, num);
    if (vw <= 45) lab(p, 107 + (49 - vw) / 2, 38, vw + 2, Fnt::S28, hok ? t.cream : t.sand, num, Mode::Clip);
    else {  // "100" khong vua 28 px
      const int w = textW(Fnt::S14, num);
      lab(p, 107 + (49 - w) / 2, 45, w + 1, Fnt::S14, t.cream, num, Mode::Clip);
    }
  }

  rect(p, 12, 81, 144, 38, t.panel, 6);
  if (e.wx.valid) {
    wxIcon(p, e.wx.icon, 27, 93, t.moss);
    lab(p, 40, 84, 28, Fnt::S14, t.cream, fmt("%d°", e.wx.temp), Mode::Clip);
    lab(p, 69, 86, 84, Fnt::S11, t.sand, e.wx.city);
  } else {
    wxIcon(p, WxIcon::Cloud, 27, 93, t.dim);
    lab(p, 40, 84, 28, Fnt::S14, t.dim, "--", Mode::Clip);
    lab(p, 69, 86, 84, Fnt::S11, t.sand, "Chưa có thời tiết");
  }
  const int un = m.unread();
  ico(p, &icon_bell, 19, 103, un ? t.warn : t.dim);
  lab(p, 36, 102, 116, un ? Fnt::S11B : Fnt::S11, un ? t.warn : t.sand, un ? fmt("%d thông báo mới", un) : std::string("Chưa có thông báo mới"));
  dots(p, t, 0);
}

// ---------------------------------------------------------------- Thoi tiet
void pageWeather(lv_obj_t* p, const Theme& t, const Model& m) {
  const Env& e = m.env;
  const Weather& w = e.wx;
  if (!w.valid) {
    rect(p, 12, 21, 144, 98, t.panel, 6);
    wxIcon(p, WxIcon::Cloud, 80, 44, t.dim);
    lab(p, 12, 58, 144, Fnt::S14, t.cream, "Chưa có dữ liệu", Mode::Dots, Al::Center);
    lab(p, 12, 82, 144, Fnt::S11, t.sand, e.wifi ? "Đang tải thời tiết" : "Đang chờ Wi-Fi", Mode::Dots, Al::Center);
    dots(p, t, 1);
    return;
  }
  rect(p, 12, 21, 144, 45, t.panel, 6);
  wxIcon(p, w.icon, 26, 44, t.moss);
  lab(p, 38, 26, 52, Fnt::S28, t.cream, fmt("%d°", w.temp), Mode::Clip);
  lab(p, 92, 24, 62, Fnt::S11, t.cream, w.desc);
  lab(p, 92, 38, 62, Fnt::S11, t.sand, fmt("Mưa %d%%", w.rain));
  if (wxStale(e)) lab(p, 38, 52, 116, Fnt::S11B, t.warn, "Cập nhật " + w.updated, Mode::Clip, Al::Right);
  else lab(p, 92, 52, 62, Fnt::S11, t.sand, fmt("Gió %d km/h", w.wind));
  for (int i = 0; i < 3; ++i) {
    const WxDay& d = w.days[i];
    int x = 12 + i * 49;
    rect(p, x, 70, 46, 50, t.panel, 6);
    lab(p, x + 2, 72, 42, Fnt::S11B, t.sand, d.dow, Mode::Dots, Al::Center);
    wxIcon(p, d.icon, x + 23, 96, t.moss);
    std::string range = fmt("%d–%d°", d.lo, d.hi);
    if (textW(Fnt::S11B, range) > 42) range = fmt("%d–%d", d.lo, d.hi);   // am hai chu so: bo dau do cho vua o
    lab(p, x + 2, 104, 42, Fnt::S11B, t.cream, range, Mode::Clip, Al::Center);
  }
  dots(p, t, 1);
}

// ---------------------------------------------------------------- Thong bao
void noteList(lv_obj_t* p, const Theme& t, const Model& m, int sel) {
  const int n = (int)m.notes.size(), rows = 3;
  const int start = sel >= rows ? sel - rows + 1 : 0;
  for (int i = 0; i < n - start && i < rows; ++i) {
    const int k = start + i, y = 21 + i * 33;
    const Notification& nt = m.notes[k];
    if (k == sel) {
      rect(p, 12, y, 144, 32, t.sel, 5);
      rect(p, 12, y + 4, 2, 24, t.moss, 1);
    }
    if (!nt.read) rect(p, 17, y + 6, 5, 5, t.warn, 3);
    lab(p, 26, y + 2, 86, Fnt::S11B, t.moss, nt.app);
    lab(p, 114, y + 2, 38, Fnt::S11, t.sand, noteTime(nt.at), Mode::Dots, Al::Right);
    lab(p, 26, y + 16, 126, Fnt::S11, nt.read ? t.sand : t.cream, oneLine(nt.sender + ": " + nt.body, 64));
  }
  if (n > rows) scrollbar(p, t, 21, 99, n, rows, start);
}

void noteEmpty(lv_obj_t* p, const Theme& t) {
  ico(p, &icon_bell, 74, 28, t.dim);
  lab(p, 12, 50, 144, Fnt::S14, t.cream, "Chưa có thông báo", Mode::Dots, Al::Center);
  lab(p, 12, 70, 144, Fnt::S11, t.sand, "Sẽ hiện ở đây", Mode::Dots, Al::Center);
}

// Do so dong cua phan sender + body cua chi tiet: dung chinh phep do cua lv_label (cung font, rong, dong cach).
int detailLines(const Notification& n) {
  lv_point_t a, b;
  lv_text_get_size(&a, n.sender.c_str(), fontOf(Fnt::S11B), 0, kLine - lineHeight(Fnt::S11B), kDetailW, LV_TEXT_FLAG_NONE);
  lv_text_get_size(&b, n.body.c_str(), fontOf(Fnt::S11), 0, kLine - lineHeight(Fnt::S11), kDetailW, LV_TEXT_FLAG_NONE);
  return (a.y + (kLine - lineHeight(Fnt::S11B)) + b.y + (kLine - lineHeight(Fnt::S11))) / kLine;
}

lv_obj_t* wrapLabel(lv_obj_t* p, int y, Fnt f, lv_color_t c, const std::string& s) {
  const int space = kLine - lineHeight(f);  // dong cach de moi dong dung 20 px
  lv_obj_t* l = lv_label_create(p);
  lv_obj_remove_style_all(l);
  lv_obj_add_style(l, styleLabel(), 0);
  lv_obj_set_style_text_font(l, fontOf(f), 0);
  lv_obj_set_style_text_color(l, c, 0);
  lv_obj_set_style_text_line_space(l, space, 0);
  lv_obj_set_style_pad_top(l, 0, 0);          // doi chieu mockup: chu cao 1 px so voi can giua, nen dat sat tren
  lv_obj_set_style_pad_bottom(l, space, 0);   // tong cao = 20 * so dong
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_pos(l, 0, y);
  lv_obj_set_width(l, kDetailW);
  lv_label_set_text(l, s.c_str());
  lv_obj_update_layout(l);
  return l;
}

void noteDetail(lv_obj_t* p, const Theme& t, const Model& m) {
  const Notification& nt = m.notes[m.sel];
  const int lines = m.scrollMax + kDetailLines > 0 ? m.scrollMax + kDetailLines : 0;
  lab(p, 12, 20, 78, Fnt::S11B, t.moss, nt.app, Mode::Marquee);
  lab(p, 100, 20, 56, Fnt::S11, t.sand, noteTime(nt.at), Mode::Dots, Al::Right);

  const int H = kLine * kDetailLines;
  lv_obj_t* win = rect(p, kDetailX, kDetailY, kDetailW, H, t.bg, 0);
  lv_obj_set_style_bg_opa(win, LV_OPA_TRANSP, 0);
  lv_obj_set_scrollable(win, true);
  lv_obj_set_scroll_dir(win, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(win, LV_SCROLLBAR_MODE_OFF);
  lv_obj_t* a = wrapLabel(win, 0, Fnt::S11B, t.cream, nt.sender);
  wrapLabel(win, lv_obj_get_height(a), Fnt::S11, t.sand, nt.body);
  lv_obj_update_layout(win);
  lv_obj_scroll_to_y(win, m.scroll * kLine, LV_ANIM_OFF);

  if (lines > kDetailLines) {
    int th = (int)lroundf((float)H * kDetailLines / lines);
    if (th < 8) th = 8;
    int ty = kDetailY + (int)lroundf((float)(H - th) * m.scroll / (lines - kDetailLines));
    rect(p, 157, kDetailY, 2, H, t.off, 1);
    rect(p, 157, ty, 2, th, t.moss, 1);
  }
  lab(p, 12, 108, 96, Fnt::S11, t.sand, "Giữ OK: quay lại", Mode::Clip);
  lab(p, 112, 108, 44, Fnt::S11, t.sand, fmt("%d/%d", m.sel + 1, (int)m.notes.size()), Mode::Clip, Al::Right);
}

void pageNotify(lv_obj_t* p, const Theme& t, const Model& m) {
  if (m.notes.empty()) { noteEmpty(p, t); if (!m.inside) dots(p, t, 2); return; }
  if (m.inside && m.detail) { noteDetail(p, t, m); return; }
  noteList(p, t, m, m.inside ? m.sel : -1);
  if (!m.inside) dots(p, t, 2);
}

// ---------------------------------------------------------------- Thiet bi
const lv_color_t kLedColor[7] = {lv_color_hex(0xF2F2F2), lv_color_hex(0xE5483D), lv_color_hex(0xF08A24), lv_color_hex(0xF2C94C),
                                 lv_color_hex(0x4CAF50), lv_color_hex(0x3D8BE5), lv_color_hex(0x9B59D6)};
const char* const kLedName[7] = {"Trắng", "Đỏ", "Cam", "Vàng", "Xanh lá", "Xanh dương", "Tím"};

void ledDot(lv_obj_t* p, const Theme& t, int x, int y, int sz, uint8_t color) {
  rect(p, x - 1, y - 1, sz + 2, sz + 2, t.cream, (sz + 2) / 2);  // vien de thay duoc mau tren moi giao dien
  rect(p, x, y, sz, sz, kLedColor[color < 7 ? color : 0], sz / 2);
}

// The giua trang (cho ghep / hoi them / day): tieu de, dong phu, dong phim.
void pairCard(lv_obj_t* p, const Theme& t, const std::string& title, lv_color_t tc, const std::string& l1, const std::string& l2, const std::string& l3, const std::string& hint) {
  rect(p, 12, 21, 144, 84, t.panel, 6);
  lab(p, 17, 28, 134, Fnt::S14, tc, title, Mode::Dots, Al::Center);
  lab(p, 17, 54, 134, Fnt::S11B, t.cream, l1, Mode::Dots, Al::Center);
  lab(p, 17, 70, 134, Fnt::S11, t.sand, l2, Mode::Dots, Al::Center);
  if (!l3.empty()) lab(p, 17, 85, 134, Fnt::S11, t.sand, l3, Mode::Dots, Al::Center);
  lab(p, 12, 108, 144, Fnt::S11, t.sand, hint, Mode::Clip, Al::Center);
}

void toggleSw(lv_obj_t* p, const Theme& t, int x, int y, bool on) {
  rect(p, x, y, 24, 11, on ? t.moss : t.off, 5);
  rect(p, x + (on ? 14 : 2), y + 2, 7, 7, on ? t.bg : t.cream, 3);
}

// Chi tiet thiet bi (sub = 3): ten, trang thai, ba muc Bat/Tat, Doi mau, Quen; hoi lai truoc khi quen.
void pageDevDetail(lv_obj_t* p, const Theme& t, const Model& m) {
  if (m.devSel < 0 || m.devSel >= (int)m.env.devs.size()) return;
  const Device& dv = m.env.devs[m.devSel];
  rect(p, 12, 21, 144, 34, t.panel, 6);
  lab(p, 17, 23, 134, Fnt::S14, dv.ok ? t.cream : t.sand, dv.name, Mode::Dots);
  const char* st = dv.pending ? "Đang gửi…" : !dv.ok ? "Không phản hồi" : dv.on ? "Bật" : "Tắt";
  lab(p, 17, 39, 134, Fnt::S11B, !dv.ok ? t.warn : (dv.on && !dv.pending) ? t.moss : t.sand, st, Mode::Dots);
  const int y0 = 58, rh = 16;
  if (m.confirm) {
    rect(p, 12, y0, 144, 48, t.panel, 6);
    lab(p, 17, y0 + 6, 134, Fnt::S11B, t.cream, "Quên " + dv.name + "?", Mode::Dots, Al::Center);
    for (int b = 0; b < 2; ++b) {
      const bool hot = m.confirmSel == b;
      const int x = 24 + b * 62;
      rect(p, x, y0 + 28, 50, 16, hot ? t.moss : t.off, 8);
      lab(p, x, y0 + 29, 50, Fnt::S11B, hot ? t.bg : t.cream, b == 0 ? "Hủy" : "Quên", Mode::Clip, Al::Center);
    }
  } else {
    for (int k = 0; k < 3; ++k) {
      const int y = y0 + k * rh;
      if (k == m.sel) {
        rect(p, 12, y, 144, rh - 1, t.sel, 5);
        rect(p, 12, y + 3, 2, rh - 7, t.moss, 1);
      }
      if (k == 0) {
        lab(p, 18, y + 1, 90, Fnt::S11B, t.cream, "Bật/Tắt", Mode::Clip);
        toggleSw(p, t, 126, y + 2, dv.on && !dv.pending);
      } else if (k == 1) {
        lab(p, 18, y + 1, 60, Fnt::S11B, t.cream, "Đổi màu", Mode::Clip);
        lab(p, 74, y + 1, 54, Fnt::S11, t.sand, kLedName[dv.color < 7 ? dv.color : 0], Mode::Dots, Al::Right);
        ledDot(p, t, 138, y + 3, 9, dv.color);
      } else {
        lab(p, 18, y + 1, 130, Fnt::S11B, t.warn, "Quên thiết bị", Mode::Clip);
      }
    }
  }
  lab(p, 12, 108, 144, Fnt::S11, t.sand, "Giữ OK: quay lại", Mode::Clip, Al::Center);
}

void pageDevices(lv_obj_t* p, const Theme& t, const Model& m) {
  if (m.inside && m.sub == 3) { pageDevDetail(p, t, m); return; }
  if (m.pairNum > 0) {
    pairCard(p, t, fmt("Thêm Đèn %d?", m.pairNum), t.moss, "Thiết bị xin ghép", "Đúng board của bạn?", "", "OK: thêm   Giữ OK: bỏ");
    return;
  }
  if (m.pairFull) {
    pairCard(p, t, "Đã đủ 7 thiết bị", t.warn, "Không ghép thêm được", "Quên bớt một thiết bị", "", "Giữ OK: hủy");
    return;
  }
  if (m.pairOpen) {
    pairCard(p, t, "Đang chờ thiết bị…", t.moss, fmt("%d s", m.pairLeft), "Giữ BOOT 3 giây", "trên công tắc", "Giữ OK: hủy");
    return;
  }
  const std::vector<Device>& d = m.env.devs;
  const int n = (int)d.size(), total = n + 1, rows = 3;  // dong cuoi: "Ghep thiet bi moi"
  const int sel = m.inside ? m.sel : -1;
  int start = sel - rows + 1 < 0 ? 0 : sel - rows + 1;
  if (n == 0) {
    lab(p, 12, 28, 144, Fnt::S14, t.cream, "Chưa có thiết bị", Mode::Dots, Al::Center);
    lab(p, 12, 48, 144, Fnt::S11, t.sand, "Ghép công tắc ESP-NOW", Mode::Dots, Al::Center);
    start = 0;
  }
  if (start > total - rows) start = total - rows;
  if (start < 0) start = 0;
  for (int i = 0; i < total - start && i < rows; ++i) {
    const int k = start + i, y = n == 0 ? 70 : 21 + i * 34;
    rect(p, 12, y, 144, 33, k == sel ? t.sel : t.panel, k == sel ? 5 : 6);
    if (k == n) {  // dong ghep
      rect(p, 22, y + 15, 12, 3, t.moss, 1);
      rect(p, 26, y + 11, 3, 11, t.moss, 1);
      lab(p, 40, y + 8, 110, Fnt::S14, t.cream, "Ghép thiết bị mới", Mode::Dots);
      continue;
    }
    const Device& dv = d[k];
    const lv_image_dsc_t* ic = dv.icon == DevIcon::Bulb ? &icon_bulb : dv.icon == DevIcon::Fan ? &icon_fan : &icon_plug;
    ico(p, ic, 18, y + 9, !dv.ok ? t.warn : dv.on ? t.moss : t.sand);
    const int nw = dv.ok ? 84 : 110;
    lab(p, 40, y + 2, nw, Fnt::S14, !dv.ok ? t.sand : t.cream, dv.name);
    const char* sub = dv.pending ? "Đang gửi…" : !dv.ok ? "Không phản hồi" : dv.on ? "Bật" : "Tắt";
    const bool strong = !dv.ok || (dv.on && !dv.pending);
    lab(p, 40, y + 19, dv.ok ? 62 : 96, strong ? Fnt::S11B : Fnt::S11, !dv.ok ? t.warn : (dv.on && !dv.pending) ? t.moss : t.sand, sub);
    if (dv.src == 0) ledDot(p, t, dv.ok ? 108 : 140, y + 21, 8, dv.color);
    if (dv.ok) {
      const bool on = dv.on && !dv.pending;
      rect(p, 126, y + 10, 26, 14, on ? t.moss : t.off, 7);
      rect(p, 126 + (on ? 14 : 2), y + 12, 10, 10, on ? t.bg : t.cream, 5);
    }
  }
  if (total > rows) scrollbar(p, t, 21, 101, total, rows, start);
  if (!m.inside) dots(p, t, 3);
}

// ---------------------------------------------------------------- Cai dat (menu cap 1; trang con la Task 6)
struct MenuItem { const lv_image_dsc_t* ic; const char* label; std::string value; };

// Trang con Wi-Fi: o trang thai (dong chu + vach song + IP), "Bat/tat Wi-Fi", mang da luu (chon = noi ngay,
// giu OK = hoi quen), dong cuoi chi dan dung app may tinh.
void pageWifi(lv_obj_t* p, const Theme& t, const Model& m) {
  const Env& e = m.env;
  const bool on = m.cfg.wifi;
  std::string st;
  lv_color_t sc = t.sand;
  if (!on || e.wst == WifiState::Off) { st = "Wi-Fi tắt"; sc = t.dim; }
  else switch (e.wst) {
    case WifiState::Connected: st = "Đã nối " + e.ssid; sc = t.moss; break;
    case WifiState::Connecting: st = "Đang nối…"; break;
    case WifiState::NoSaved: st = "Chưa có mạng"; break;
    default:
      sc = t.warn;
      st = e.werr == WifiErr::BadPass ? "Sai mật khẩu" : e.werr == WifiErr::NoAp ? "Không thấy mạng" : "Không nối được";
  }
  const bool up = on && e.wst == WifiState::Connected;
  rect(p, 12, 21, 144, 34, t.panel, 6);
  lab(p, 17, 23, up ? 100 : 134, Fnt::S11B, sc, st, Mode::Dots);
  if (up) signalBars(p, 136, 24, e.bars, e.bars >= 2 ? t.moss : t.warn, t.off);
  const bool other = on && e.wst == WifiState::Failed && e.werr == WifiErr::Other;
  lab(p, 17, 38, 134, Fnt::S11, t.sand, up ? e.ip : other ? fmt("Mã lỗi %d", e.wreason) : std::string(), Mode::Dots);

  const int n = (int)e.nets.size(), total = 1 + n, rows = 3, y0 = 58, rh = 16;
  const int sel = m.sel;
  if (m.confirm && sel >= 1 && sel <= n) {
    rect(p, 12, y0, 144, 48, t.panel, 6);
    lab(p, 17, y0 + 6, 134, Fnt::S11B, t.cream, e.nets[sel - 1], Mode::Dots, Al::Center);
    for (int b = 0; b < 2; ++b) {
      const bool hot = m.confirmSel == b;
      const int x = 24 + b * 62;
      rect(p, x, y0 + 28, 50, 16, hot ? t.moss : t.off, 8);
      lab(p, x, y0 + 29, 50, Fnt::S11B, hot ? t.bg : t.cream, b == 0 ? "Nối" : "Quên", Mode::Clip, Al::Center);
    }
  } else {
    int start = sel - rows + 1 < 0 ? 0 : sel - rows + 1;
    if (start > total - rows) start = total - rows;
    if (start < 0) start = 0;
    for (int i = 0; i < total - start && i < rows; ++i) {
      const int k = start + i, y = y0 + i * rh;
      if (k == sel) {
        rect(p, 12, y, 144, rh - 1, t.sel, 5);
        rect(p, 12, y + 3, 2, rh - 7, t.moss, 1);
      }
      if (k == 0) {
        lab(p, 18, y + 1, 90, Fnt::S11B, t.cream, "Bật/tắt Wi-Fi", Mode::Clip);
        rect(p, 126, y + 2, 24, 11, on ? t.moss : t.off, 5);
        rect(p, 126 + (on ? 14 : 2), y + 4, 7, 7, on ? t.bg : t.cream, 3);
      } else {
        const std::string& nm = e.nets[k - 1];
        const bool cur = up && nm == e.ssid;
        lab(p, 18, y + 1, cur ? 112 : 134, cur ? Fnt::S11B : Fnt::S11, cur ? t.moss : t.cream, nm, Mode::Dots);
        if (cur) ico(p, &icon_wifi, 136, y + 1, t.moss);
      }
    }
    if (total > rows) scrollbar(p, t, y0, rows * rh - 1, total, rows, start);
  }
  lab(p, 12, 108, 144, Fnt::S11, t.sand, "Thêm mạng bằng app PC", Mode::Clip, Al::Center);
}

// Trang con Anh tu dien thoai (BLE): mot man theo trang thai. Ma ghep chi hien o day (khong bao gio ra Serial/status).
void pageBle(lv_obj_t* p, const Theme& t, const Model& m) {
  const BleInfo& b = m.env.ble;
  rect(p, 12, 21, 144, 84, t.panel, 6);
  switch (b.state) {
    case BleState::Waiting:
      lab(p, 17, 25, 134, Fnt::S11B, t.moss, "Đang chờ điện thoại", Mode::Dots);
      lab(p, 17, 43, 134, Fnt::S11, t.sand, "Mở trang Retro trên", Mode::Dots);
      lab(p, 17, 57, 134, Fnt::S11, t.sand, "điện thoại rồi bấm", Mode::Dots);
      lab(p, 17, 71, 134, Fnt::S11, t.sand, "\"Kết nối\"", Mode::Dots);
      break;
    case BleState::Pairing: {
      const std::string code = fmt("%06u", (unsigned)(b.passkey % 1000000u));
      lab(p, 17, 25, 134, Fnt::S11B, t.moss, "Mã ghép", Mode::Dots);
      lab(p, 17, 44, 134, Fnt::S28, t.cream, code, Mode::Clip, Al::Center);
      lab(p, 17, 84, 134, Fnt::S11, t.sand, "Nhập mã trên điện thoại", Mode::Dots, Al::Center);
      break;
    }
    case BleState::Connected:
      lab(p, 17, 25, 134, Fnt::S11B, t.moss, "Đã nối", Mode::Dots);
      lab(p, 17, 43, 134, Fnt::S11, t.sand, "Chọn ảnh trên điện thoại", Mode::Dots);
      break;
    case BleState::Receiving: {
      const int pct = b.pct < 0 ? 0 : b.pct > 100 ? 100 : b.pct;
      lab(p, 17, 25, 134, Fnt::S11B, t.moss, fmt("Đang nhận %d%%", pct), Mode::Dots);
      rect(p, 18, 50, 132, 10, t.off, 5);
      if (pct > 0) rect(p, 18, 50, 132 * pct / 100 < 10 ? 10 : 132 * pct / 100, 10, t.moss, 5);
      lab(p, 17, 70, 134, Fnt::S11, t.sand, "Đừng rời xa dock", Mode::Dots);
      break;
    }
    case BleState::NoMem:
      lab(p, 17, 25, 134, Fnt::S11B, t.warn, "Không đủ bộ nhớ,", Mode::Dots);
      lab(p, 17, 41, 134, Fnt::S11B, t.warn, "thử lại sau", Mode::Dots);
      break;
    default:  // Off: het 120 s ranh, hoac chua kip bat
      lab(p, 17, 25, 134, Fnt::S11B, t.dim, "Bluetooth đã tắt", Mode::Dots);
      lab(p, 17, 43, 134, Fnt::S11, t.sand, "Thoát ra rồi vào lại", Mode::Dots);
  }
  lab(p, 12, 108, 144, Fnt::S11, t.sand, "Giữ OK: quay lại", Mode::Clip, Al::Center);
}

void pageSettings(lv_obj_t* p, const Theme& t, const Model& m) {
  if (m.inside && m.sub == 1) { pageWifi(p, t, m); return; }
  if (m.inside && m.sub == 2) { pageBle(p, t, m); return; }
  const MenuItem items[5] = {
      {&icon_display, "Màn hình", ""},
      {&icon_wifi, "Wi-Fi", m.env.wifi ? "Đã nối" : "Mất"},
      {&icon_photo, "Ảnh từ điện thoại", ""},
      {&icon_zb, "Zigbee", fmt("%d thiết bị", (int)m.env.devs.size())},
      {&icon_chip, "Thiết bị", ""},
  };
  const int sel = m.inside ? m.sel : -1;
  for (int i = 0; i < 5; ++i) {
    const int y = 21 + i * 20;
    if (i == sel) {
      rect(p, 12, y, 144, 20, t.sel, 5);
      rect(p, 12, y + 4, 2, 12, t.moss, 1);
    }
    const MenuItem& it = items[i];
    ico(p, it.ic, 17, y + 10 - (int)it.ic->header.h / 2, t.moss);
    const int lx = 17 + (int)it.ic->header.w + 7;
    const int lw = textW(Fnt::S11B, it.label);
    lab(p, lx, y + 3, lw + 1, Fnt::S11B, t.cream, it.label, Mode::Clip);
    ico(p, &icon_chev, 145, y + 5, t.moss);
    const int vx = lx + lw + 6, vr = 145 - 7;
    if (!it.value.empty() && vr - vx > 8) lab(p, vx, y + 3, vr - vx, Fnt::S11, t.sand, it.value, Mode::Dots, Al::Right);
  }
  if (!m.inside) dots(p, t, 4);
}

// ---------------------------------------------------------------- Man cho: dong ho la roi
struct Leaf { int x0, y0, speed, frame; };
Leaf g_leaf[12];

void leafExec(void* var, int32_t v) {
  lv_obj_t* o = (lv_obj_t*)var;
  Leaf& L = g_leaf[(intptr_t)lv_obj_get_user_data(o)];
  int y = ((v + L.y0 + 16) % 144) - 16;
  int x = L.x0 + ((lv_trigo_sin((int16_t)(y * 4)) * 4) >> 15);
  lv_obj_set_pos(o, x, y);
  int f = (v / 9) & 7;
  if (f != L.frame) { L.frame = f; lv_image_set_src(o, icon_leaf_frames[f]); }
}

void pageIdle(lv_obj_t* p, const Theme& t, const Model& m) {
  for (int i = 0; i < 12; ++i) {
    Leaf& L = g_leaf[i];
    L.x0 = i % 2 ? 4 + (i * 13) % 30 : 124 + (i * 11) % 28;
    L.y0 = (i * 53) % 128;
    L.speed = 4 + (i % 5) * 3 / 2;
    L.frame = (i * 3) & 7;
    lv_obj_t* o = ico(p, icon_leaf_frames[L.frame], L.x0, L.y0, i % 2 ? t.leaf : t.moss);
    lv_obj_set_user_data(o, (void*)(intptr_t)i);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, o);
    lv_anim_set_exec_cb(&a, leafExec);
    lv_anim_set_values(&a, 0, 143);
    lv_anim_set_duration(&a, (uint32_t)(144 * 1000 / L.speed));
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&a, lv_anim_path_linear);
    lv_anim_start(&a);
  }
  // gio 28 px (font chi co so): hau to SA/CH cua kieu 12 gio dung chu 14 canh phai cua cum
  std::string clk = clockText(m), suffix;
  size_t sp = clk.find(' ');
  if (sp != std::string::npos) { suffix = clk.substr(sp + 1); clk.resize(sp); }
  const int cw = textW(Fnt::S28, clk), sw = suffix.empty() ? 0 : textW(Fnt::S14, suffix) + 4;
  const int x0 = (kW - (cw + sw)) / 2;
  lab(p, x0, 36, cw + 2, Fnt::S28, t.cream, clk, Mode::Clip);
  if (sw) lab(p, x0 + cw + 4, 45, sw + 2, Fnt::S14, t.moss, suffix, Mode::Clip);
  lab(p, 0, 74, kW, Fnt::S11, t.sand, m.env.date, Mode::Dots, Al::Center);
}

// Mau gio tren anh theo do sang vung anh duoi no (khong theo giao dien): nen toi -> chu trang tren nen den mo,
// nen sang -> chu den tren nen trang mo. Chi doi style khi kieu sang/toi doi.
void idleClockColor(const uint16_t* px) {
  if (!g.clkBg) return;
  // Vung tre +-10 quanh nguong: anh dong sat nguong khong lam chu chop doi mau moi khung.
  const int l = regionLuma(px, g.clkX, g.clkY, g.clkW, g.clkH);
  const int bright = g.clkBright < 0 ? (l >= kLumaBright ? 1 : 0)
                     : g.clkBright ? (l >= kLumaBright - 10 ? 1 : 0) : (l >= kLumaBright + 10 ? 1 : 0);
  if (bright == g.clkBright) return;
  g.clkBright = bright;
  lv_obj_set_style_bg_color(g.clkBg, bright ? lv_color_white() : lv_color_black(), 0);
  lv_obj_set_style_bg_opa(g.clkBg, bright ? LV_OPA_70 : LV_OPA_60, 0);
  for (lv_obj_t* l : g.clkLab)
    if (l) lv_obj_set_style_text_color(l, bright ? lv_color_hex(0x141414) : lv_color_white(), 0);
}

// Man cho co anh: canvas 160x128 tro thang vao bo dem cua IdlePlayer, gio de len tren nen toi mo.
void pageIdleImage(lv_obj_t* p, const Theme& t, const Model& m) {
  g.canvas = lv_canvas_create(p);
  lv_obj_remove_style_all(g.canvas);
  lv_canvas_set_buffer(g.canvas, (void*)m.idlePx, kW, 128, LV_COLOR_FORMAT_RGB565);
  lv_obj_set_pos(g.canvas, 0, 0);
  g.seq = m.idleSeq;
  g.clkBg = g.clkLab[0] = g.clkLab[1] = nullptr;
  g.clkBright = -1;
  const int pos = m.cfg.idleClock;  // 0 duoi phai, 1 giua, 2 an, 3 duoi trai, 4 tren trai, 5 tren phai
  if (pos == 2) return;
  std::string clk = clockText(m), suffix;
  size_t sp = clk.find(' ');
  if (sp != std::string::npos) { suffix = clk.substr(sp + 1); clk.resize(sp); }
  if (pos == 1) {  // giua, 28 px nhu pageIdle
    const int cw = textW(Fnt::S28, clk), sw = suffix.empty() ? 0 : textW(Fnt::S14, suffix) + 4;
    const int x0 = (kW - (cw + sw)) / 2;
    g.clkX = x0 - 6; g.clkY = 44; g.clkW = cw + sw + 12; g.clkH = lineHeight(Fnt::S28) + 4;
    g.clkBg = rect(p, g.clkX, g.clkY, g.clkW, g.clkH, lv_color_black(), 5);
    g.clkLab[0] = lab(p, x0, 46, cw + 2, Fnt::S28, t.cream, clk, Mode::Clip);
    if (sw) g.clkLab[1] = lab(p, x0 + cw + 4, 55, sw + 2, Fnt::S14, t.cream, suffix, Mode::Clip);
  } else {  // mot goc, 14 px
    const std::string all = suffix.empty() ? clk : clk + " " + suffix;
    const int w = textW(Fnt::S14, all), h = lineHeight(Fnt::S14);
    const bool left = pos == 3 || pos == 4, top = pos == 4 || pos == 5;
    g.clkW = w + 8; g.clkH = h + 4;
    g.clkX = left ? 6 : kW - g.clkW - 6;
    g.clkY = top ? 6 : 128 - g.clkH - 4;
    g.clkBg = rect(p, g.clkX, g.clkY, g.clkW, g.clkH, lv_color_black(), 4);
    g.clkLab[0] = lab(p, g.clkX + 4, g.clkY + 2, w + 2, Fnt::S14, t.cream, all, Mode::Clip);
  }
  idleClockColor(m.idlePx);
}

// ---------------------------------------------------------------- dong bo
struct Hash {
  uint32_t h = 2166136261u;
  void b(const void* d, size_t n) { const unsigned char* c = (const unsigned char*)d; for (size_t i = 0; i < n; ++i) { h ^= c[i]; h *= 16777619u; } }
  void u(int32_t v) { b(&v, sizeof v); }
  void s(const std::string& v, size_t cap = (size_t)-1) { b(v.data(), v.size() < cap ? v.size() : cap); u((int32_t)v.size()); }
};

int itemCountOf(const Model& m) {
  switch (m.page) {
    case Page::Notify: return (int)m.notes.size();
    case Page::Devices: return m.inside && m.sub == 3 ? 3 : (int)m.env.devs.size() + 1;  // + dong "Ghep thiet bi moi"
    case Page::Settings: return m.inside && m.sub == 1 ? 1 + (int)m.env.nets.size() : m.inside && m.sub == 2 ? 1 : 5;
    default: return 0;
  }
}

uint32_t signature(const Model& m) {
  Hash h;
  h.u((int)m.page); h.u(m.inside); h.u(m.detail); h.u(m.sel); h.u(m.scroll); h.u(m.idle);
  h.u(m.idle && m.idlePx != nullptr); if (m.idle && m.idlePx) h.u(m.cfg.idleClock);
  h.u(m.cfg.theme); h.u(m.cfg.clock);
  // Nhiet do, do am chi hien o Trang chu: trang khac (nhat la man cho la roi) khong dung lai cay moi lan DHT doi.
  if (!m.idle && m.page == Page::Home) {
    h.u(std::isnan(m.temp) ? INT32_MIN : (int32_t)lroundf((m.temp + m.cfg.tempOffset) * 10));
    h.u(std::isnan(m.hum) ? INT32_MIN : (int32_t)lroundf(m.hum));
  }
  const Env& e = m.env;
  h.u(e.minutes); h.s(e.date); h.u(e.wifi); h.u(e.bars);
  h.u(wxStale(e));
  if (m.page == Page::Settings && m.inside && m.sub == 1) {  // trang con Wi-Fi: moi thu no hien
    h.u(m.cfg.wifi); h.u(m.confirm); h.u(m.confirmSel); h.u((int)e.wst); h.u((int)e.werr);
    h.s(e.ssid); h.s(e.ip); h.u(e.wreason); h.u((int)e.nets.size());
    for (const std::string& n : e.nets) h.s(n);
  }
  if (m.page == Page::Settings && m.inside && m.sub == 2) {  // trang BLE: trang thai, ma ghep, tien do
    h.u((int)e.ble.state); h.u((int32_t)e.ble.passkey); h.u(e.ble.pct);
  }
  h.u(m.sub); h.u(m.confirm); h.u(m.confirmSel);
  if (m.page == Page::Devices) {
    h.u(m.devSel); h.u(m.pairOpen); h.u(m.pairFull); h.u(m.pairNum);
    if (m.pairOpen) h.u(m.pairLeft);
  }
  h.u(e.wx.valid); h.s(e.wx.city); h.s(e.wx.desc); h.s(e.wx.updated);
  h.u((int)e.wx.icon); h.u(e.wx.temp); h.u(e.wx.rain); h.u(e.wx.wind);
  for (const WxDay& d : e.wx.days) { h.s(d.dow); h.u((int)d.icon); h.u(d.lo); h.u(d.hi); }
  h.u((int)e.devs.size());
  for (const Device& d : e.devs) { h.s(d.name); h.u(d.on); h.u(d.ok); h.u(d.pending); h.u((int)d.icon); h.u(d.color); h.u(d.src); }
  h.u((int)m.notes.size()); h.u(m.unread());
  if (m.page == Page::Notify) {
    for (const Notification& n : m.notes) { h.s(n.app); h.s(n.sender); h.s(n.body, 64); h.u((int32_t)n.at); h.u(n.read); }
    if (m.detail && m.sel >= 0 && m.sel < (int)m.notes.size()) h.s(m.notes[m.sel].body);
  }
  return h.h;
}

}  // namespace

void uiInit() {
  themeApply(themeAt(0));
  lv_obj_t* old = g.scr;
  g.scr = lv_obj_create(nullptr);
  lv_obj_remove_style_all(g.scr);
  lv_obj_set_scrollable(g.scr, false);
  lv_obj_set_style_bg_opa(g.scr, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(g.scr, themeAt(0).bg, 0);
  lv_screen_load(g.scr);
  if (old && old != g.scr) lv_obj_delete(old);
  g.sig = 0;
  g.built = false;
  g.canvas = nullptr;
  g.clkBg = g.clkLab[0] = g.clkLab[1] = nullptr;
}

void uiSync(Model& m, uint32_t) {
  // 1. hop dong voi Model: so muc, kep sel, dong chi tiet khi khong con thong bao
  m.itemCount = itemCountOf(m);
  const int hi = m.itemCount > 0 ? m.itemCount - 1 : 0;
  if (m.sel > hi) m.sel = hi;
  if (m.sel < 0) m.sel = 0;
  if (m.sub && !(m.page == Page::Settings && m.inside) && !(m.page == Page::Devices && m.inside && m.sub == 3)) { m.sub = 0; m.confirm = false; }
  m.checkConfirm();  // sel ra ngoai danh sach, hoac mang doi SSID (USB quen/them mang): dong the Noi/Quen
  if (m.detail && (m.page != Page::Notify || !m.inside || m.notes.empty())) { m.detail = false; m.scroll = 0; }
  if (m.detail) {
    int lines = detailLines(m.notes[m.sel]);
    m.scrollMax = lines > kDetailLines ? lines - kDetailLines : 0;
    if (m.scroll > m.scrollMax) m.scroll = m.scrollMax;
    if (m.scroll < 0) m.scroll = 0;
  } else {
    m.scrollMax = 0;
    m.scroll = 0;
  }

  // 2. ve lai khi thu nhin thay doi
  if (!g.scr) return;
  const uint32_t sig = signature(m);
  if (g.built && sig == g.sig) {
    if (g.canvas && m.idle && m.idlePx && m.idleSeq != g.seq) {  // khung anh moi: chi ve lai canvas
      g.seq = m.idleSeq;
      lv_obj_invalidate(g.canvas);
      idleClockColor(m.idlePx);
    }
    return;
  }
  g.sig = sig;
  g.built = true;
  g.canvas = nullptr;
  g.clkBg = g.clkLab[0] = g.clkLab[1] = nullptr;
  const Theme& t = themeAt(m.cfg.theme);
  lv_obj_clean(g.scr);
  lv_obj_set_style_bg_color(g.scr, t.bg, 0);
  if (m.idle) {
    if (m.idlePx) pageIdleImage(g.scr, t, m); else pageIdle(g.scr, t, m);
    return;
  }
  ico(g.scr, &icon_vine, 0, 18, t.leaf);
  const bool back = m.inside && (m.page == Page::Notify || m.page == Page::Devices || m.page == Page::Settings);
  switch (m.page) {
    case Page::Home: pageHome(g.scr, t, m); break;
    case Page::Weather: pageWeather(g.scr, t, m); break;
    case Page::Notify: pageNotify(g.scr, t, m); break;
    case Page::Devices: pageDevices(g.scr, t, m); break;
    case Page::Settings: pageSettings(g.scr, t, m); break;
  }
  header(g.scr, t, m, back);   // thanh tren cung ve sau cung: de len day leo
}
