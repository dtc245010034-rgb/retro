// Test dung anh giao dien LVGL tren PC: dung man 160x128 RGB565 (bo dem tung phan 160x16 nhu tren board),
// chup PNG vao <thu muc ra>, va KIEM TRA (that bai thi thoat ma != 0):
//  - duyet cay doi tuong: moi lv_label nam tron trong khung cha va trong man hinh, khong chong len label khac
//    (so tung glyph that), nhan khong cat chu (CLIP) thi chu phai vua, nhan khong cat dau (glyph nam trong dong)
//  - moi ky tu hien ra deu co glyph trong font (khong o vuong), font co du tap ky tu cua cleanText
//  - noi dung mong doi tung trang (vd. temp=NAN hien "--"), chi tiet thong bao cuon dung 2 dong, dai nhat khong tran
//  - ban than bo kiem tra phai bat duoc loi (tu kiem tra bang man hinh co loi co y)
// 5 trang x 3 mau x 2 bo du lieu (thuong, dai nhat) = 30 anh chinh, kem cac anh bo sung va sheet.png (3x).
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>
#include <malloc.h>

#include "idleplay.h"
#include "imgstore.h"
#include "lvgl.h"
#include "memfs.h"
#include "model.h"
#include "png.h"
#include "text.h"
#include "ui.h"

static const int W = 160, H = 128;
static uint16_t g_fb[W * H];
alignas(4) static uint8_t g_buf1[W * 16 * 2], g_buf2[W * 16 * 2];
static lv_display_t* g_disp;
static std::string g_out;
static int g_fail = 0, g_checks = 0, g_png = 0;
static std::string g_ctx = "-";
static bool g_quiet = false;

static void report(const char* cat, const char* fmt, ...) {
  char b[400];
  va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
  if (!g_quiet) std::printf("  LOI [%s] %s: %s\n", cat, g_ctx.c_str(), b);
  ++g_fail;
}
#define CHECK(c) do { ++g_checks; if (!(c)) report("kiem tra", "%s (dong %d)", #c, __LINE__); } while (0)

// ---------------------------------------------------------------- man hinh gia
static void flush_cb(lv_display_t* d, const lv_area_t* a, uint8_t* px) {
  const uint16_t* p = (const uint16_t*)px;
  int w = lv_area_get_width(a);
  for (int y = a->y1; y <= a->y2; ++y)
    for (int x = a->x1; x <= a->x2; ++x) g_fb[y * W + x] = p[(y - a->y1) * w + (x - a->x1)];
  lv_display_flush_ready(d);
}

static void settle(uint32_t ms = 0) {
  if (ms) { lv_tick_inc(ms); lv_timer_handler(); }
  lv_obj_update_layout(lv_screen_active());
  lv_obj_invalidate(lv_screen_active());
  lv_refr_now(g_disp);
}

static std::vector<uint8_t> frame() {
  std::vector<uint8_t> rgb(W * H * 3);
  for (int i = 0; i < W * H; ++i) {
    uint16_t p = g_fb[i];
    uint8_t r = (p >> 11) & 31, g = (p >> 5) & 63, b = p & 31;
    rgb[i * 3] = (r << 3) | (r >> 2); rgb[i * 3 + 1] = (g << 2) | (g >> 4); rgb[i * 3 + 2] = (b << 3) | (b >> 2);
  }
  return rgb;
}

// ---------------------------------------------------------------- kiem tra cay
struct Lab { lv_obj_t* o; lv_area_t box, vis; std::string text; const lv_font_t* font; std::vector<lv_area_t> ink; bool single; bool fits = true; };

static std::vector<uint32_t> decode(const std::string& s) {
  std::vector<uint32_t> o;
  for (size_t i = 0; i < s.size();) {
    unsigned char c = s[i];
    int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
    uint32_t cp = n == 1 ? c : c & (0xFF >> (n + 1));
    for (int k = 1; k < n && i + k < s.size(); ++k) cp = (cp << 6) | (s[i + k] & 0x3F);
    o.push_back(cp); i += n;
  }
  return o;
}

static bool inter(const lv_area_t& a, const lv_area_t& b) { return a.x1 <= b.x2 && b.x1 <= a.x2 && a.y1 <= b.y2 && b.y1 <= a.y2; }
static bool inside(const lv_area_t& a, const lv_area_t& o) { return a.x1 >= o.x1 && a.x2 <= o.x2 && a.y1 >= o.y1 && a.y2 <= o.y2; }
static lv_area_t clip(const lv_area_t& a, const lv_area_t& b) {
  lv_area_t r = {std::max(a.x1, b.x1), std::max(a.y1, b.y1), std::min(a.x2, b.x2), std::min(a.y2, b.y2)};
  return r;
}

// Thu thap label (de quy); kiem tra tung label; tra ve danh sach de kiem tra chong len nhau.
static void walk(lv_obj_t* o, lv_area_t vis, std::vector<Lab>& out, bool top) {
  lv_area_t a; lv_obj_get_coords(o, &a);
  if (!top) vis = clip(vis, a);
  lv_obj_t* par = lv_obj_get_parent(o);
  if (lv_obj_check_type(o, &lv_label_class)) {
    Lab l; l.o = o; l.box = a; l.vis = vis; l.text = lv_label_get_text(o);
    l.font = lv_obj_get_style_text_font(o, LV_PART_MAIN);
    lv_label_long_mode_t mode = lv_label_get_long_mode(o);
    int32_t ls = lv_obj_get_style_text_letter_space(o, LV_PART_MAIN);
    int32_t pl = lv_obj_get_style_pad_left(o, LV_PART_MAIN), pr = lv_obj_get_style_pad_right(o, LV_PART_MAIN);
    int32_t pt = lv_obj_get_style_pad_top(o, LV_PART_MAIN), pb = lv_obj_get_style_pad_bottom(o, LV_PART_MAIN);
    lv_area_t content = {a.x1 + pl, a.y1 + pt, a.x2 - pr, a.y2 - pb};
    l.single = mode != LV_LABEL_LONG_MODE_WRAP && l.text.find('\n') == std::string::npos;

    // 2. glyph: moi ky tu co glyph; chu nam trong dong; mang vet muc cho kiem tra chong len nhau
    int32_t line_h = l.font->line_height, base = l.font->base_line;
    std::vector<uint32_t> cps = decode(l.text);
    int32_t cw = lv_area_get_width(&content), tw = 0;
    std::vector<lv_font_glyph_dsc_t> gs;
    for (size_t i = 0; i < cps.size(); ++i) {
      lv_font_glyph_dsc_t g; memset(&g, 0, sizeof g);
      uint32_t c = cps[i], nx = i + 1 < cps.size() ? cps[i + 1] : 0;
      if (c == '\n') { gs.push_back(g); continue; }
      ++g_checks;
      if (!lv_font_get_glyph_dsc(l.font, &g, c, nx) || g.is_placeholder) {
        report("thieu glyph", "U+%04X trong \"%.30s\"", c, l.text.c_str());
        memset(&g, 0, sizeof g);
      }
      gs.push_back(g);
      tw += lv_font_get_glyph_width(l.font, c, nx) + ls;
    }
    if (tw > 0) tw -= ls;
    l.fits = tw <= cw;
    // 3. nhan cat chu (CLIP): chu phai vua khung, khong duoc bi cat am tham
    if (mode == LV_LABEL_LONG_MODE_CLIP && l.single && tw > cw) report("chu tran nhan", "\"%.30s\" rong %d > khung %d", l.text.c_str(), tw, cw);
    int32_t inkTop = a.y1, inkBot = a.y2;   // phan chu that su ve ra theo chieu doc (khung label cao hon chu mot chut)
    if (l.single) {
      inkTop = INT32_MAX; inkBot = INT32_MIN;
      lv_text_align_t al = lv_obj_get_style_text_align(o, LV_PART_MAIN);
      int32_t x0 = content.x1 + (tw >= cw || al == LV_TEXT_ALIGN_LEFT || al == LV_TEXT_ALIGN_AUTO ? 0
                                 : al == LV_TEXT_ALIGN_CENTER ? (cw - tw) / 2 : cw - tw);
      int32_t cur = 0;
      for (size_t i = 0; i < cps.size(); ++i) {
        const lv_font_glyph_dsc_t& g = gs[i];
        uint32_t nx = i + 1 < cps.size() ? cps[i + 1] : 0;
        if (g.box_w > 0 && g.box_h > 0) {
          int32_t gy = (line_h - base) - g.box_h - g.ofs_y;
          if (gy < 0 || gy + g.box_h > line_h) report("chu bi cat dong", "U+%04X lech [%d,%d) ngoai dong 0..%d", cps[i], gy, gy + g.box_h, line_h);
          lv_area_t r = {x0 + cur + g.ofs_x, content.y1 + gy, x0 + cur + g.ofs_x + g.box_w - 1, content.y1 + gy + g.box_h - 1};
          inkTop = std::min(inkTop, r.y1); inkBot = std::max(inkBot, r.y2);
          r = clip(r, content);  // phan nam ngoai khung khong ve
          if (r.x1 <= r.x2 && r.y1 <= r.y2) l.ink.push_back(r);
        }
        cur += lv_font_get_glyph_width(l.font, cps[i], nx) + ls;
      }
    } else {
      l.ink.push_back(content);  // nhieu dong: coi ca khung chu la muc
    }
    if (inkTop > inkBot) { inkTop = a.y1; inkBot = a.y2; }
    // 1. khung cha: phan chu (ngang: khung label; doc: net chu that) phai nam tron trong cha va trong man hinh.
    //    Cha cuon duoc (cua so chi tiet) thi chi xet chieu ngang vi noi dung cuon qua lai la co y.
    lv_area_t shown = {a.x1, inkTop, a.x2, inkBot};
    if (par) {
      lv_area_t pa; lv_obj_get_coords(par, &pa);
      bool scrollable = lv_obj_is_scrollable(par);
      bool ok = scrollable ? (shown.x1 >= pa.x1 && shown.x2 <= pa.x2) : inside(shown, pa);
      if (!ok) report("tran khung cha", "\"%.30s\" (%d,%d)-(%d,%d) ngoai cha (%d,%d)-(%d,%d)", l.text.c_str(), shown.x1, shown.y1, shown.x2, shown.y2, pa.x1, pa.y1, pa.x2, pa.y2);
    }
    lv_area_t scr = {0, 0, W - 1, H - 1};
    if (!inside(clip(shown, vis), scr) || lv_area_get_width(&vis) <= 0) report("ra ngoai man hinh", "\"%.30s\"", l.text.c_str());
    // nhan nhieu dong (WRAP): dong dai nhat khong duoc rong hon khung (tu dai khong ngat duoc)
    if (mode == LV_LABEL_LONG_MODE_WRAP) {
      lv_point_t sz;
      lv_text_get_size(&sz, l.text.c_str(), l.font, ls, lv_obj_get_style_text_line_space(o, LV_PART_MAIN), cw, LV_TEXT_FLAG_NONE);
      ++g_checks;
      if (sz.x > cw) report("chu tran nhan", "dong dai %d > khung %d trong nhan nhieu dong", sz.x, cw);
    }
    out.push_back(l);
  }
  uint32_t n = lv_obj_get_child_count(o);
  for (uint32_t i = 0; i < n; ++i) walk(lv_obj_get_child(o, i), vis, out, false);
}

static std::vector<std::string> g_nofit;  // nhan co chu rong hon khung (bi cat/"...")
static std::vector<std::string> g_texts;  // chu cua anh vua kiem tra

static void checkTree(lv_obj_t* root = nullptr) {
  if (!root) root = lv_screen_active();
  lv_obj_update_layout(root);
  std::vector<Lab> labs;
  lv_area_t full = {0, 0, W - 1, H - 1};
  walk(root, full, labs, true);
  g_texts.clear(); g_nofit.clear();
  for (auto& l : labs) { g_texts.push_back(l.text); if (!l.fits) g_nofit.push_back(l.text); }
  for (size_t i = 0; i < labs.size(); ++i)
    for (size_t j = i + 1; j < labs.size(); ++j) {
      bool hit = false;
      for (auto& a : labs[i].ink) {
        lv_area_t ca = clip(a, labs[i].vis);
        if (ca.x1 > ca.x2 || ca.y1 > ca.y2) continue;
        for (auto& b : labs[j].ink) {
          lv_area_t cb = clip(b, labs[j].vis);
          if (cb.x1 > cb.x2 || cb.y1 > cb.y2) continue;
          if (inter(ca, cb)) { hit = true; break; }
        }
        if (hit) break;
      }
      ++g_checks;
      if (hit) report("chong len nhau", "\"%.24s\" va \"%.24s\"", labs[i].text.c_str(), labs[j].text.c_str());
    }
}

// Nhan DOTS: LVGL ghi de cuoi chu bang "..." ngay trong bo nho nhan, nen so khop theo phan con lai.
static bool has(const std::string& s) {
  for (auto& t : g_texts) {
    if (t == s) return true;
    if (t.size() > 3 && t.compare(t.size() - 3, 3, "...") == 0 && s.compare(0, t.size() - 3, t, 0, t.size() - 3) == 0) return true;
  }
  return false;
}
static bool hasPrefix(const std::string& s) {
  for (auto& t : g_texts) if (t.compare(0, s.size(), s) == 0) return true;
  return false;
}
static void expect(std::initializer_list<const char*> exact) {
  for (const char* s : exact) { ++g_checks; if (!has(s)) report("noi dung", "thieu chu \"%s\"", s); }
}
// Chu s phai co mat va vua khung nhan (khong bi cat bang \"...\"): do theo pixel, khong chi so chuoi.
static void expectFit(std::initializer_list<const char*> exact) {
  for (const char* s : exact) {
    ++g_checks;
    bool exact = false;  // LVGL (che do Dots) ghi "..." vao chinh nhan khi cat: phai thay dung nguyen chuoi
    for (auto& t : g_texts) if (t == s) exact = true;
    if (!exact) report("chu tran nhan", "\"%s\" bi cat (khong con nguyen ven) hoac thieu", s);
    for (auto& t : g_nofit) if (t == s) { report("chu tran nhan", "\"%s\" rong hon khung nhan", s); break; }
  }
}
static void expectNo(std::initializer_list<const char*> exact) {
  for (const char* s : exact) { ++g_checks; if (has(s)) report("noi dung", "khong duoc co chu \"%s\"", s); }
}

// ---------------------------------------------------------------- du lieu
static Notification note(const char* app, const char* from, const char* body, uint32_t at, bool read) {
  Notification n; n.app = app; n.sender = from; n.body = body; n.at = at; n.read = read; return n;
}

static const char* kLongBody =
    "Chào cả nhóm, tuần này chúng mình cần hoàn thiện báo cáo cuối kỳ trước chiều thứ Sáu. Phần mạch điện và sơ đồ nguyên lý do bạn Hoa phụ trách, "
    "phần lập trình vi điều khiển do bạn Bình đảm nhiệm, còn phần thuyết minh và slide thuyết trình xin giao cho bạn Cúc. Mọi người nhớ kiểm tra lại "
    "chính tả, các đơn vị đo, số liệu thực nghiệm và hình ảnh minh họa trước khi gửi. Xem thêm tại https://example.invalid/duong-dan-rat-dai-khong-co-khoang-trang-nao "
    "và nhớ đọc kỹ hướng dẫn nộp bài. Cảm ơn mọi người rất nhiều, chúc cả nhóm làm việc thật hiệu quả và giữ gìn sức khỏe!";

// Cat theo ky tu (khong cat giua UTF-8) de co dung n ky tu.
static std::string firstChars(const std::string& s, size_t n) {
  std::string o; size_t c = 0;
  for (size_t i = 0; i < s.size() && c < n;) {
    unsigned char b = s[i]; int len = b < 0x80 ? 1 : b < 0xE0 ? 2 : b < 0xF0 ? 3 : 4;
    o.append(s, i, len); i += len; ++c;
  }
  return o;
}
static size_t countChars(const std::string& s) { return decode(s).size(); }

static Model makeModel(bool longData, int theme) {
  Model m;
  m.cfg.theme = (uint8_t)theme;
  m.temp = longData ? 88.8f : 27.1f;
  m.hum = longData ? 100.f : 62.f;
  Env& e = m.env;
  e.minutes = longData ? 12 * 60 + 38 : 9 * 60 + 41;
  e.date = longData ? "CN 31/12" : "T5 3/12";
  e.wifi = true; e.bars = 3;
  Weather& w = e.wx;
  w.valid = true; w.updated = "09:30";
  e.epoch = 1800000000u; w.fetchedAt = e.epoch - 120;   // moi lay 2 phut truoc
  if (!longData) {
    w.city = "Đà Lạt"; w.desc = "Mây rải rác"; w.icon = WxIcon::Part; w.temp = 29; w.rain = 40; w.wind = 8;
    w.days[0] = {"T6", WxIcon::Part, 24, 31}; w.days[1] = {"T7", WxIcon::Rain, 23, 30}; w.days[2] = {"CN", WxIcon::Sun, 24, 32};
    e.ssid = "Dog"; e.ip = "192.168.1.23"; e.wst = WifiState::Connected; e.nets = {"Dog", "402"};
    e.devs = {{"Đèn bàn", true, true, false, DevIcon::Bulb}, {"Quạt mini", false, true, false, DevIcon::Fan},
              {"Đèn ngủ ở cửa sổ phòng khách", false, false, false, DevIcon::Bulb}, {"Ổ cắm bàn làm việc", true, true, false, DevIcon::Plug}};
    m.notes = {note("Discord", "Bạn Hoa", "Tối nay họp nhóm lúc 8 giờ nhé, nhớ mang theo bảng mạch đã hàn xong.", 9 * 60 + 38, false),
               note("Thư điện tử", "Hệ thống nộp bài", "Bài nộp của bạn đã được ghi nhận lúc 09:12. Kết quả sẽ có trong 3 ngày làm việc.", 9 * 60 + 12, false),
               note("Lịch", "Nhắc việc", "14:00 Học Vi xử lý, phòng thực hành tầng 3.", 8 * 60 + 30, true),
               note("Tin nhắn", "Nhóm Cờ Vua", "Giải tuần này dời sang chủ nhật.", 0xFFFFFFFFu, true)};
  } else {
    w.city = "Thành phố Hồ Chí Minh"; w.desc = "Mưa rào rải rác kèm dông"; w.icon = WxIcon::Rain; w.temp = 38; w.rain = 100; w.wind = 128;
    w.days[0] = {"T6", WxIcon::Rain, -12, 38}; w.days[1] = {"T7", WxIcon::Cloud, 23, 30}; w.days[2] = {"CN", WxIcon::Part, 24, 32};
    for (int i = 0; i < 10; ++i)
      e.devs.push_back({i == 0 ? "Đèn ngủ ở cửa sổ phòng khách rộng" : "Công tắc hành lang số " + std::to_string(i), i % 2 == 0, i % 3 != 0, false,
                        static_cast<DevIcon>(i % 3)});
    for (int i = 0; i < 20; ++i) {
      Notification n;
      n.app = i == 0 ? firstChars("Ứng dụng học tập trực tuyến của trường Đại học Bách Khoa", 40) : "Ứng dụng số " + std::to_string(i);
      n.sender = i == 0 ? "Nhóm Đồ án Vi xử lý, lớp Điện tử Viễn thông khóa đặc biệt" : "Người gửi thứ " + std::to_string(i);
      n.body = firstChars(kLongBody, 500);
      n.at = 12 * 60 + 38 - i; n.read = i > 3;
      m.notes.push_back(n);
    }
  }
  return m;
}

// ---------------------------------------------------------------- chup
struct Shot { std::string name; std::vector<uint8_t> rgb; };
static std::vector<Shot> g_shots;
static uint32_t g_now = 1000;

static void save(const std::string& name) {
  std::vector<uint8_t> rgb = frame();
  std::set<int> distinct;  // anh khong duoc trang tron
  for (size_t i = 0; i < rgb.size(); i += 3) distinct.insert(rgb[i] << 16 | rgb[i + 1] << 8 | rgb[i + 2]);
  ++g_checks;
  if (distinct.size() < 4) report("anh trong", "chi %zu mau", distinct.size());
  if (!png::write(g_out + "/" + name + ".png", rgb, W, H)) report("ghi png", "%s", name.c_str());
  ++g_png;
  g_shots.push_back({name, rgb});
}

// Cua so chi tiet thong bao: cao 3 dong x 20 px, noi dung la boi cua 20 px, vi tri cuon dung bang m.scroll dong.
static lv_obj_t* findWindow(lv_obj_t* o) {
  for (uint32_t i = 0; i < lv_obj_get_child_count(o); ++i) {
    lv_obj_t* c = lv_obj_get_child(o, i);
    if (lv_obj_is_scrollable(c) && lv_obj_get_child_count(c) > 0 && lv_obj_check_type(lv_obj_get_child(c, 0), &lv_label_class)) return c;
    if (lv_obj_t* r = findWindow(c)) return r;
  }
  return nullptr;
}
static void checkWindow(const Model& m) {
  lv_obj_t* w = findWindow(lv_screen_active());
  ++g_checks;
  if (!w) { report("cua so", "khong thay cua so cuon cua chi tiet"); return; }
  int32_t content = lv_obj_get_scroll_top(w) + lv_obj_get_scroll_bottom(w) + lv_obj_get_height(w);
  CHECK(lv_obj_get_height(w) == 60);
  CHECK(content % 20 == 0);
  CHECK(lv_obj_get_scroll_y(w) == m.scroll * 20);
  CHECK((content - 60) / 20 == m.scrollMax || (content <= 60 && m.scrollMax == 0));
}

// Dung Model len man hinh roi chup, kiem tra cay. Tra ve sau khi uiSync da sua m.
static void shot(const std::string& name, Model& m) {
  g_ctx = name;
  uiSync(m, g_now);
  settle();
  checkTree();
  if (m.inside && m.detail && m.page == Page::Notify) checkWindow(m);
  save(name);
}

static const char* kPageName[5] = {"1-home", "2-thoitiet", "3-thongbao", "4-thietbi", "5-caidat"};
static const char* kDataName[2] = {"thuong", "dainhat"};

static void setupPage(Model& m, int page, bool longData) {
  m.page = static_cast<Page>(page);
  m.inside = false; m.detail = false; m.sel = 0;
  if (page == 2) {                 // thuong: danh sach; dai nhat: chi tiet thong bao dai
    m.inside = true;
    if (longData) { m.detail = true; m.notes[0].read = true; }
  }
  if (page == 3) { m.inside = true; m.sel = longData ? 2 : 1; }   // danh sach thiet bi, dang chon
  if (page == 4) { m.inside = true; m.sel = longData ? 3 : 1; }   // menu Cai dat, dang chon
}

static void expectPage(int page, bool longData) {
  switch (page) {
    case 0:
      expect({"Retro", longData ? "12:38" : "09:41", "Trong phòng", "°C", "Ẩm %"});
      if (!longData) expect({"27,1", "62", "Đà Lạt", "29°", "2 thông báo mới"});
      else expect({"88,8", "100", "Thành phố Hồ Chí Minh", "38°", "4 thông báo mới"});
      break;
    case 1:
      expect({"Thời tiết"});
      if (!longData) expect({"29°", "Mây rải rác", "Mưa 40%", "Gió 8 km/h", "T6", "24–31°", "T7", "23–30°", "CN", "24–32°"});
      else expect({"38°", "Mưa rào rải rác kèm dông", "Mưa 100%", "Gió 128 km/h", "-12–38"});
      break;
    case 2:
      expect({"Thông báo"});
      if (!longData) expect({"Discord", "09:38", "Thư điện tử", "Lịch"});
      else expect({"Nhóm Đồ án Vi xử lý, lớp Điện tử Viễn thông khóa đặc biệt", "Giữ OK: quay lại", "1/20", "12:38"});
      break;
    case 3:
      expect({"Thiết bị"});
      expect({"Đèn ngủ ở cửa sổ phòng khách rộng"} /*dai nhat*/);
      break;
    case 4:
      expect({"Cài đặt", "Màn hình", "Wi-Fi", "Ảnh từ điện thoại", "Zigbee", "Thiết bị"});
      expect({longData ? "10 thiết bị" : "4 thiết bị"});
      break;
  }
}

static void bad(const char* what) { g_ctx = what; }

// ---------------------------------------------------------------- tu kiem tra bo kiem tra
static void selfTest() {
  int before = g_fail;
  lv_obj_t* scr = lv_obj_create(NULL);
  lv_screen_load(scr);
  lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
  lv_obj_set_scrollable(scr, false);
  lv_obj_t* par = lv_obj_create(scr);
  lv_obj_set_pos(par, 10, 10); lv_obj_set_size(par, 50, 20);
  lv_obj_set_scrollable(par, false);
  lv_obj_t* a = lv_label_create(par);                 // tran khung cha
  lv_obj_set_style_text_font(a, &ui_font_11, 0);
  lv_label_set_long_mode(a, LV_LABEL_LONG_MODE_CLIP);
  lv_label_set_text(a, "Rat dai qua khung cha");
  lv_obj_set_size(a, 120, 17);
  lv_obj_t* b = lv_label_create(scr);                 // chong len label khac
  lv_obj_set_style_text_font(b, &ui_font_11, 0);
  lv_obj_set_pos(b, 70, 60); lv_label_set_text(b, "Chong len nhau");
  lv_obj_t* c = lv_label_create(scr);
  lv_obj_set_style_text_font(c, &ui_font_11, 0);
  lv_obj_set_pos(c, 72, 64); lv_label_set_text(c, "Chong len nhau");
  lv_obj_t* d = lv_label_create(scr);                 // glyph khong co trong font (emoji la)
  lv_obj_set_style_text_font(d, &ui_font_11, 0);
  lv_obj_set_pos(d, 5, 100); lv_label_set_text(d, "La \xF0\x9F\x8C\xBF");
  lv_obj_t* e2 = lv_label_create(scr);                // chu 28 khong co chu cai
  lv_obj_set_style_text_font(e2, &ui_font_28, 0);
  lv_obj_set_pos(e2, 5, 80); lv_label_set_text(e2, "AB");
  lv_obj_t* f = lv_label_create(scr);                 // chu dai hon nhan CLIP
  lv_obj_set_style_text_font(f, &ui_font_14, 0);
  lv_label_set_long_mode(f, LV_LABEL_LONG_MODE_CLIP);
  lv_obj_set_pos(f, 5, 40); lv_obj_set_size(f, 30, 21);
  lv_label_set_text(f, "Chu bi cat am tham");
  std::string saved = g_ctx; g_ctx = "tu kiem tra";
  int n0 = g_fail;
  g_quiet = true;
  // chay kiem tra va dem loi theo loai bang cach chan report: dem so loi roi tru lai
  checkTree();
  int found = g_fail - n0;
  g_quiet = false;
  g_fail = before;  // loi co y khong tinh vao ket qua
  g_ctx = saved;
  ++g_checks;
  if (found < 5) report("tu kiem tra", "bo kiem tra chi bat %d loi co y (can >= 5: tran cha, chong len, thieu glyph x2, chu tran nhan)", found);
  else std::printf("tu kiem tra: bat dung %d loi co y\n", found);
  lv_obj_delete(scr);
}

// ---------------------------------------------------------------- font
static std::set<uint32_t> allowedSet() {
  std::set<uint32_t> s;
  for (unsigned cp = 0x20; cp <= 0x2100; ++cp) {
    if (cp >= 0xD800 && cp < 0xE000) continue;
    std::string u;
    if (cp < 0x80) u += (char)cp;
    else if (cp < 0x800) { u += (char)(0xC0 | (cp >> 6)); u += (char)(0x80 | (cp & 0x3F)); }
    else { u += (char)(0xE0 | (cp >> 12)); u += (char)(0x80 | ((cp >> 6) & 0x3F)); u += (char)(0x80 | (cp & 0x3F)); }
    if (cp == 0x20 || cleanText(u, 8) == u) s.insert(cp);
  }
  return s;
}

static void glyphSheets() {
  std::set<uint32_t> allowed = allowedSet();
  std::vector<uint32_t> vn;
  for (uint32_t c : allowed) if (c >= 0xC0 && c <= 0x1EF9) vn.push_back(c);
  g_ctx = "glyph";
  CHECK(vn.size() == 134);
  const lv_font_t* fonts[3] = {&ui_font_11, &ui_font_11b, &ui_font_14};
  const char* fn[3] = {"11", "11b", "14"};
  for (int f = 0; f < 3; ++f) {
    g_ctx = std::string("glyph font ") + fn[f];
    for (uint32_t c : allowed) {
      lv_font_glyph_dsc_t g; memset(&g, 0, sizeof g);
      ++g_checks;
      if (!lv_font_get_glyph_dsc(fonts[f], &g, c, 0) || g.is_placeholder) report("thieu glyph", "U+%04X", c);
    }
  }
  g_ctx = "glyph font 28";
  for (uint32_t c : std::vector<uint32_t>{'0', '1', '2', '3', '4', '5', '6', '7', '8', '9', ':', '.', ',', '-', 0xB0}) {
    lv_font_glyph_dsc_t g; memset(&g, 0, sizeof g);
    ++g_checks;
    if (!lv_font_get_glyph_dsc(&ui_font_28, &g, c, 0) || g.is_placeholder) report("thieu glyph", "U+%04X", c);
  }
  // anh in du 134 chu: moi font mot man hinh (14 px chia hai nua cho vua man 128 px)
  struct Part { const lv_font_t* font; size_t from, to; const char* name; };
  Part parts[] = {{&ui_font_11, 0, 134, "glyph-11"}, {&ui_font_11b, 0, 134, "glyph-11b"}, {&ui_font_14, 0, 67, "glyph-14-a"}, {&ui_font_14, 67, 134, "glyph-14-b"}};
  for (auto& p : parts) {
    g_ctx = p.name;
    lv_obj_t* scr = lv_obj_create(NULL);
    lv_screen_load(scr);
    lv_obj_set_scrollable(scr, false);
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x1f2a1c), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    std::string txt;
    for (size_t i = p.from; i < p.to; ++i) {
      uint32_t c = vn[i];
      txt += (char)(0xE0 | (c >> 12)); txt += (char)(0x80 | ((c >> 6) & 0x3F)); txt += (char)(0x80 | (c & 0x3F));
      if (c < 0x800) { txt.resize(txt.size() - 3); txt += (char)(0xC0 | (c >> 6)); txt += (char)(0x80 | (c & 0x3F)); }
    }
    lv_obj_t* l = lv_label_create(scr);
    lv_obj_set_style_text_font(l, p.font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(0xEDE6D3), 0);
    lv_obj_set_style_pad_all(l, 0, 0);
    lv_obj_set_style_text_line_space(l, 0, 0);
    lv_obj_set_pos(l, 2, 2); lv_obj_set_width(l, 156);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    lv_label_set_text(l, txt.c_str());
    settle();
    CHECK(lv_obj_get_y(l) + lv_obj_get_height(l) <= H);     // du 134 chu van nam trong man hinh
    // moi chu lech x khong qua 156 va tung label nam trong man hinh
    checkTree();
    save(p.name);
    lv_screen_load(lv_obj_create(NULL));
    lv_obj_delete(scr);
  }
}

// ---------------------------------------------------------------- 30 anh chinh va anh bo sung
static void mainShots() {
  for (int page = 0; page < 5; ++page)
    for (int th = 0; th < 3; ++th)
      for (int ld = 0; ld < 2; ++ld) {
        Model m = makeModel(ld, th);
        setupPage(m, page, ld);
        char name[96];
        std::snprintf(name, sizeof name, "%s-t%d-%s", kPageName[page], th, kDataName[ld]);
        shot(name, m);
        expectPage(page, ld);
        // hop dong uiSync <-> Model
        if (page == 2) CHECK(m.itemCount == (int)m.notes.size());
        if (page == 3) CHECK(m.itemCount == (int)m.env.devs.size() + 1);
        if (page == 4) CHECK(m.itemCount == 5);
        if (page < 2) CHECK(m.itemCount == 0);
      }
}

static void extraShots() {
  // temp = NAN: hien "--", khong hien so
  for (int th = 0; th < 3; ++th) {
    Model m = makeModel(false, th);
    m.temp = NAN; m.hum = NAN;
    char name[64]; std::snprintf(name, sizeof name, "6-home-nan-t%d", th);
    shot(name, m);
    expect({"--", "--", "Cảm biến lỗi"});
    expectNo({"27,1", "62", "nan", "NAN", "-nan"});
  }
  {  // mat Wi-Fi
    Model m = makeModel(false, 0);
    m.env.wifi = false; m.env.bars = 0;
    shot("6-home-matwifi", m); expectNo({"Mất", "Tốt"});
    Model w = makeModel(false, 0);
    w.env.wifi = false; w.page = Page::Weather;
    shot("6-thoitiet-moi-matmang", w); expect({"Cập nhật 09:30"}); expectNo({"Gió 8 km/h"});  // mat mang: du lieu moi van bao gio cap nhat
    w.env.wifi = true; w.env.bars = 3;
    shot("6-thoitiet-moi", w); expect({"Gió 8 km/h"}); expectNo({"Cập nhật"});                 // co mang, moi: hien gio
    w.env.wx.fetchedAt = w.env.epoch - 40 * 60;
    shot("6-thoitiet-cu", w); expect({"Cập nhật 09:30"}); expectNo({"Gió 8 km/h"});
    w.env.wx.fetchedAt = w.env.epoch - 30 * 60;   // dung 30 phut: chua cu
    shot("6-thoitiet-30phut", w); expect({"Gió 8 km/h"});
    Model w2 = makeModel(true, 1); w2.page = Page::Weather; w2.env.wx.fetchedAt = w2.env.epoch - 3 * 3600;
    shot("6-thoitiet-cu-dai", w2); expect({"Cập nhật 09:30"});
  }
  {  // chua co thoi tiet; chua co gio
    Model m = makeModel(false, 0);
    m.env.wx = Weather(); m.env.minutes = -1; m.page = Page::Weather;
    shot("6-thoitiet-chuacodulieu", m); expect({"--:--"});
    Model h = makeModel(false, 1); h.env.wx = Weather();
    shot("6-home-chuacothoitiet", h);
  }
  {  // trang
    Model m = makeModel(false, 0);
    m.notes.clear(); m.page = Page::Notify;
    shot("6-thongbao-rong", m); expect({"Chưa có thông báo"});
    m.inside = true;
    shot("6-thongbao-rong-trong", m); expect({"Chưa có thông báo"});
    Model d = makeModel(false, 0);
    d.env.devs.clear(); d.page = Page::Devices;
    shot("6-thietbi-rong", d); expect({"Chưa có thiết bị"});
    Model h = makeModel(false, 0); h.notes.clear();
    shot("6-home-khongthongbao", h); expect({"Chưa có thông báo mới"});
  }
  {  // thong bao: ds 20 muc cuoi cung, chi tiet thuong, chi tiet dai o giua va cuoi
    Model m = makeModel(true, 0);
    m.page = Page::Notify; m.inside = true; m.sel = 19;
    shot("6-thongbao-ds-cuoi", m); CHECK(m.sel == 19);
    Model n = makeModel(false, 0);
    n.page = Page::Notify; n.inside = true; n.detail = true; n.sel = 0;
    shot("6-thongbao-chitiet", n); expect({"Bạn Hoa", "Giữ OK: quay lại", "1/4"});
    Model l = makeModel(true, 0);
    l.page = Page::Notify; l.inside = true; l.detail = true; l.sel = 0;
    shot("6-thongbao-dai-dau", l);
    int mx = l.scrollMax;
    CHECK(mx > 3);                       // 500 ky tu co dau, rong 142 px: nhieu hon 3 dong
    g_ctx = "cuon chi tiet";
    // bam xuong tung buoc: moi lan 2 dong, ve dung scrollMax, sau do sang thong bao ke
    int steps = 0, last = 0;
    while (l.scroll < mx && steps < 100) {
      l.press(Key::Down, g_now);
      uiSync(l, g_now);
      CHECK(l.scroll - last <= 2 && l.scroll >= last);
      last = l.scroll; ++steps;
      if (steps == 3) { settle(); checkTree(); save("6-thongbao-dai-giua"); }
    }
    CHECK(l.scroll == mx);
    CHECK(steps == (mx + 1) / 2);
    settle(); checkTree(); save("6-thongbao-dai-cuoi");
    // cuon cuoi: cua so 60 px phai chung dong cuoi (khong cat nua dong)
    l.press(Key::Down, g_now); uiSync(l, g_now);
    CHECK(l.sel == 1 && l.scroll == 0);
    shot("6-thongbao-dai-ke", l);
  }
  {  // thiet bi: khong chon, dang gui, mat lien lac
    Model m = makeModel(false, 0);
    m.page = Page::Devices;
    shot("6-thietbi-khongchon", m);
    m.env.devs[1].pending = true; m.inside = true; m.sel = 1;
    shot("6-thietbi-danggui", m); expect({"Đang gửi…"});
    m.sel = 2;
    shot("6-thietbi-mat", m); expect({"Không phản hồi"});
    Model v = makeModel(true, 1);
    v.page = Page::Devices; v.inside = true; v.sel = 9;   // het danh sach: cuon xuong cuoi
    shot("6-thietbi-cuoi", v);
  }
  {  // chang 7: ESP-NOW (danh sach 0/1/7 thiet bi, dong ghep, chi tiet, cho ghep, hoi them, day)
    auto mk = [](int n, int theme) {
      Model m = makeModel(false, theme);
      m.page = Page::Devices; m.env.devs.clear();
      for (int i = 0; i < n; ++i) {
        Device d; d.name = "Đèn " + std::to_string(i + 1); d.on = i % 2 == 0; d.ok = i != 2; d.color = (uint8_t)(i % 7); d.idx = i;
        d.icon = DevIcon::Bulb; m.env.devs.push_back(d);
      }
      return m;
    };
    for (int th = 0; th < 3; ++th) {
      Model z = mk(0, th); z.inside = true; z.sel = 0;
      char nm[48]; std::snprintf(nm, sizeof nm, "10-tb-0-t%d", th);
      shot(nm, z); expect({"Chưa có thiết bị", "Ghép thiết bị mới"}); CHECK(z.itemCount == 1);
      Model one = mk(1, th); one.inside = true; one.sel = 1;
      std::snprintf(nm, sizeof nm, "10-tb-1-t%d", th);
      shot(nm, one); expect({"Đèn 1", "Bật", "Ghép thiết bị mới"}); CHECK(one.itemCount == 2);
      Model sev = mk(7, th); sev.inside = true; sev.sel = 7;
      std::snprintf(nm, sizeof nm, "10-tb-7-cuoi-t%d", th);
      shot(nm, sev); expect({"Ghép thiết bị mới"}); CHECK(sev.itemCount == 8);
      Model s0 = mk(7, th); s0.inside = true; s0.sel = 2;
      std::snprintf(nm, sizeof nm, "10-tb-7-dau-t%d", th);
      shot(nm, s0); expectFit({"Đèn 1", "Đèn 2", "Đèn 3", "Không phản hồi"});
      Model det = mk(3, th); det.inside = true; det.sub = 3; det.devSel = 0; det.sel = 1;
      std::snprintf(nm, sizeof nm, "10-tb-chitiet-t%d", th);
      shot(nm, det); expect({"Đèn 1", "Bật", "Bật/Tắt", "Đổi màu", "Trắng", "Quên thiết bị", "Giữ OK: quay lại"}); CHECK(det.itemCount == 3 && det.sub == 3);
      det.devSel = 1; det.env.devs[1].color = 5; det.sel = 2;
      std::snprintf(nm, sizeof nm, "10-tb-chitiet-xanh-t%d", th);
      shot(nm, det); expect({"Đèn 2", "Tắt", "Xanh dương"});
      det.devSel = 2; det.sel = 0;
      std::snprintf(nm, sizeof nm, "10-tb-chitiet-mat-t%d", th);
      shot(nm, det); expectFit({"Đèn 3", "Không phản hồi"});
      det.confirm = true; det.confirmSel = 1;
      std::snprintf(nm, sizeof nm, "10-tb-quen-t%d", th);
      shot(nm, det); expect({"Quên Đèn 3?", "Hủy", "Quên"});
      Model w = mk(2, th); w.inside = true; w.sel = 2; w.pairOpen = true; w.pairLeft = 42;
      std::snprintf(nm, sizeof nm, "10-tb-cho-t%d", th);
      shot(nm, w); expectFit({"Đang chờ thiết bị…", "42 s", "Giữ BOOT 3 giây", "trên công tắc", "Giữ OK: hủy"});
      w.pairNum = 3;
      std::snprintf(nm, sizeof nm, "10-tb-them-t%d", th);
      shot(nm, w); expectFit({"Thêm Đèn 3?", "Thiết bị xin ghép", "Đúng board của bạn?", "OK: thêm   Giữ OK: bỏ"});
      w.pairNum = 0; w.pairFull = true;
      std::snprintf(nm, sizeof nm, "10-tb-du-t%d", th);
      shot(nm, w); expectFit({"Đã đủ 7 thiết bị", "Không ghép thêm được", "Quên bớt một thiết bị", "Giữ OK: hủy"});
    }
    // ten dai khong tran
    Model lg = mk(2, 1); lg.inside = true; lg.sub = 3; lg.devSel = 0; lg.env.devs[0].name = "Đèn ngủ ở cửa sổ phòng khách rộng"; lg.sel = 0;
    shot("10-tb-chitiet-dai", lg);
  }
  {  // cai dat
    Model m = makeModel(false, 0);
    m.page = Page::Settings;
    shot("6-caidat-khongchon", m);
    m.inside = true; m.sel = 4;
    shot("6-caidat-cuoi", m); CHECK(m.sel == 4);
  }
  {  // Cai dat > Wi-Fi
    auto wifi = [](int theme) { Model m = makeModel(false, theme); m.page = Page::Settings; m.inside = true; m.sub = 1; return m; };
    Model a = wifi(0);
    shot("6-wifi-danoi", a); expect({"Wi-Fi", "Đã nối Dog", "192.168.1.23", "Bật/tắt Wi-Fi", "402", "Thêm mạng bằng app PC"});
    Model b = wifi(1); b.env.wst = WifiState::Connecting; b.env.wifi = false; b.env.ssid.clear(); b.env.ip.clear();
    shot("6-wifi-dangnoi", b); expect({"Đang nối…"});
    Model c = wifi(2); c.env.wst = WifiState::Failed; c.env.werr = WifiErr::BadPass; c.env.wifi = false; c.env.ssid.clear(); c.env.ip.clear(); c.sel = 2;
    shot("6-wifi-saimk", c); expect({"Sai mật khẩu"});
    c.env.werr = WifiErr::NoAp; shot("6-wifi-khongthay", c); expect({"Không thấy mạng"});
    c.env.werr = WifiErr::Other; c.env.wreason = 205; shot("6-wifi-loikhac", c); expect({"Không nối được", "Mã lỗi 205"});
    c.env.wreason = 36; c.cfg.theme = 1; shot("6-wifi-loikhac-36", c); expect({"Không nối được", "Mã lỗi 36"});
    Model d = wifi(0); d.cfg.wifi = false; d.env.wst = WifiState::Off; d.env.wifi = false; d.env.ssid.clear(); d.env.ip.clear();
    shot("6-wifi-tat", d); expect({"Wi-Fi tắt"});
    Model n = wifi(0); n.env.wst = WifiState::NoSaved; n.env.nets.clear(); n.env.wifi = false; n.env.ssid.clear(); n.env.ip.clear();
    shot("6-wifi-chuacomang", n); expect({"Chưa có mạng"});
    // 5 mang, SSID 32 byte co dau, dang noi mang dai nhat
    Model f = wifi(0);
    const std::string long32 = "Nhà Bạn Hoa Đà Lạt Phòng";   // dung 32 byte, co dau
    CHECK(long32.size() == 32);
    f.env.nets = {long32, "Quán Cà Phê Số Một", "402", "Ký túc xá B3 - Tầng 4 - P.4", "Dog"};
    f.env.ssid = long32; f.env.ip = "192.168.100.200"; f.env.bars = 1;
    shot("6-wifi-5mang-dau", f);
    f.sel = 3; shot("6-wifi-5mang-giua", f);
    f.sel = 5; shot("6-wifi-5mang-cuoi", f); CHECK(f.sel == 5);
    f.confirm = true; f.sel = 4; f.confirmSel = 0; f.confirmSsid = f.env.nets[3];   // nhu Ok tren mang: nho SSID
    shot("6-wifi-the-noi", f); expect({"Ký túc xá B3 - Tầng 4 - P.4", "Nối", "Quên"});
    f.confirmSel = 1; shot("6-wifi-the-quen", f);
    f.sel = 1; f.confirmSsid = f.env.nets[0];
    shot("6-wifi-the-32byte", f); expect({long32.c_str(), "Nối", "Quên"});
    Model g = wifi(2); g.env.nets[0] = std::string(32, 'W');
    g.confirm = true; g.sel = 1; g.confirmSel = 1; g.confirmSsid = g.env.nets[0];
    shot("6-wifi-the-32W", g);
  }
  {  // Cai dat > Anh tu dien thoai (BLE): 5 trang thai x 3 giao dien
    for (int th = 0; th < 3; ++th) {
      auto ble = [th](BleState st) { Model m = makeModel(false, th); m.page = Page::Settings; m.inside = true; m.sub = 2; m.env.ble.state = st; return m; };
      char nm[64];
      Model a = ble(BleState::Waiting);
      std::snprintf(nm, sizeof nm, "9-ble-cho-t%d", th); shot(nm, a);
      expect({"Ảnh điện thoại", "Đang chờ điện thoại", "Mở trang Retro trên", "điện thoại rồi bấm", "\"Kết nối\"", "Giữ OK: quay lại"});
      Model b = ble(BleState::Pairing); b.env.ble.passkey = 123456;
      std::snprintf(nm, sizeof nm, "9-ble-ma-t%d", th); shot(nm, b);
      expect({"Mã ghép", "123456", "Nhập mã trên điện thoại"});
      b.env.ble.passkey = 42;   // so ngan: dem so 0 phia truoc
      std::snprintf(nm, sizeof nm, "9-ble-ma-so0-t%d", th); shot(nm, b); expect({"000042"});
      b.env.ble.passkey = 999999;
      std::snprintf(nm, sizeof nm, "9-ble-ma-rong-t%d", th); shot(nm, b); expect({"999999"});
      Model c = ble(BleState::Connected);
      std::snprintf(nm, sizeof nm, "9-ble-danoi-t%d", th); shot(nm, c); expect({"Đã nối", "Chọn ảnh trên điện thoại"});
      Model d = ble(BleState::Receiving); d.env.ble.pct = 42;
      std::snprintf(nm, sizeof nm, "9-ble-nhan-t%d", th); shot(nm, d); expect({"Đang nhận 42%"});
      d.env.ble.pct = 100; std::snprintf(nm, sizeof nm, "9-ble-nhan100-t%d", th); shot(nm, d); expect({"Đang nhận 100%"});
      d.env.ble.pct = 0; std::snprintf(nm, sizeof nm, "9-ble-nhan0-t%d", th); shot(nm, d); expect({"Đang nhận 0%"});
      Model e = ble(BleState::NoMem);
      std::snprintf(nm, sizeof nm, "9-ble-hetbonho-t%d", th); shot(nm, e); expect({"Không đủ bộ nhớ,", "thử lại sau"});
      Model f = ble(BleState::Off);
      std::snprintf(nm, sizeof nm, "9-ble-tat-t%d", th); shot(nm, f); expect({"Bluetooth đã tắt"});
    }
    Model m = makeModel(false, 0); m.page = Page::Settings; m.inside = true; m.sub = 2; m.sel = 3;
    uiSync(m, g_now); CHECK(m.itemCount == 1 && m.sel == 0);
  }
  {  // sel vuot gioi han khi danh sach co lai: uiSync ep ve hop le
    Model m = makeModel(false, 0);
    m.page = Page::Notify; m.inside = true; m.sel = 3;
    shot("6-kep-sel-truoc", m);
    m.notes.resize(2);
    uiSync(m, g_now);
    CHECK(m.sel == 1 && m.itemCount == 2);
    m.notes.clear();
    uiSync(m, g_now);
    CHECK(m.sel == 0 && m.itemCount == 0);
    Model d = makeModel(false, 0);
    d.page = Page::Notify; d.inside = true; d.detail = true; d.sel = 2;
    d.notes.clear();
    uiSync(d, g_now);
    CHECK(!d.detail);
  }
  // man cho: dong ho la roi, 12 gio
  for (int th = 0; th < 3; ++th) {
    Model m = makeModel(th == 1, th);
    m.idle = true;
    char name[64]; std::snprintf(name, sizeof name, "7-cho-t%d", th);
    shot(name, m); expect({th == 1 ? "12:38" : "09:41", th == 1 ? "CN 31/12" : "T5 3/12"});
  }
  {
    Model m = makeModel(false, 0);
    m.idle = true; m.cfg.clock = 1; m.env.minutes = 13 * 60 + 5;
    shot("7-cho-12gio", m); expect({"1:05", "CH"});
    Model h = makeModel(false, 0); h.cfg.clock = 1; h.env.minutes = 0;
    shot("7-home-12gio-nuadem", h); expect({"12:00 SA"});
  }
  {  // man cho co anh (Task 18): anim3.rv, 3 kieu gio, ten anh 40 ky tu co dau (khong hien tren dock)
    std::string rv;
    {
      FILE* f = std::fopen("tests/host/data/rv/anim3.rv", "rb");
      CHECK(f != nullptr);
      if (f) { char b[4096]; size_t n; while ((n = std::fread(b, 1, sizeof b, f)) > 0) rv.append(b, n); std::fclose(f); }
    }
    MemFs fs; ImgStore store; store.begin(fs);
    const std::string name = "Ảnh hoàng hôn trên đồi chè Mộc Châu đẹp!";  // 40 ky tu
    const uint32_t crc = crc32Update(0, (const uint8_t*)rv.data(), rv.size());
    uint32_t have = 0; int file = -1;
    CHECK(store.start(name, (uint32_t)rv.size(), crc, 0) == ImgErr::Ok);
    for (size_t o = 0; o < rv.size(); o += 1024) {
      size_t n = std::min<size_t>(1024, rv.size() - o);
      CHECK(store.chunk((uint32_t)o, (const uint8_t*)rv.data() + o, n, 0, have) == ImgErr::Ok);
    }
    CHECK(store.finish(file) == ImgErr::Ok);
    IdlePlayer pl; pl.enter(store, 0);
    CHECK(pl.active());
    const char* kNames[6] = {"goc", "giua", "an", "duoi-trai", "tren-trai", "tren-phai"};
    for (int ck = 0; ck < 6; ++ck) {
      Model m = makeModel(false, 0);
      m.idle = true; m.idlePx = pl.pixels(); m.idleImg = pl.file(); m.idleSeq = 1; m.cfg.idleClock = (uint8_t)ck;
      char nm[64]; std::snprintf(nm, sizeof nm, "8-cho-anh-gio-%s", kNames[ck]);
      shot(nm, m);
      if (ck == 2) expectNo({"09:41"}); else expect({"09:41"});
      expectNo({"T5 3/12"});  // ngay chi hien o man cho la roi
      // goc khong co gio phai la diem cua khung anh: duoi trai khi gio o tren/phai, tren trai khi gio o duoi/giua
      const int probe = (ck == 3 || ck == 4) ? (H - 1) * W + W - 1 : (ck == 5 ? (H - 1) * W : 0);
      CHECK(g_fb[probe] == pl.pixels()[probe]);
    }
    {  // mau gio tu chon theo nen, doi ngay khi khung moi sang/toi khac (giao dien sang lan toi)
      std::vector<uint16_t> keep(pl.pixels(), pl.pixels() + W * H);
      uint16_t* px = const_cast<uint16_t*>(pl.pixels());
      for (int th = 0; th < 3; ++th) {
        Model m = makeModel(false, th);
        m.idle = true; m.idlePx = pl.pixels(); m.idleImg = pl.file(); m.idleSeq = 10; m.cfg.idleClock = 0;
        std::fill(px, px + W * H, (uint16_t)0xFFFF);  // anh trang
        uiSync(m, g_now); settle();
        const int at = (H - 4 - 9) * W + (W - 8);       // le phai trong nen mo cua gio goc duoi phai
        CHECK(((g_fb[at] >> 11) & 31) >= 20);           // nen trang mo
        std::fill(px, px + W * H, (uint16_t)0x0000);  // khung ke den
        m.idleSeq = 11; uiSync(m, g_now); settle();
        CHECK(((g_fb[at] >> 11) & 31) <= 4);            // nen den mo
        char nm[64]; std::snprintf(nm, sizeof nm, "8-cho-anh-gio-tren-den-t%d", th);
        shot(nm, m); expect({"09:41"});
      }
      std::copy(keep.begin(), keep.end(), px);
    }
    {  // khung moi: chi invalidate canvas, pixel doi theo bo dem
      Model m = makeModel(false, 0);
      m.idle = true; m.idlePx = pl.pixels(); m.idleImg = pl.file(); m.idleSeq = 1; m.cfg.idleClock = 2;
      uiSync(m, g_now); settle();
      uint16_t* px = const_cast<uint16_t*>(pl.pixels());
      px[5 * W + 5] = 0xF800;
      uiSync(m, g_now); settle();
      m.idleSeq = 2;
      uiSync(m, g_now); settle();
      CHECK(g_fb[5 * W + 5] == 0xF800);
      // anh het: ve lai dong ho la roi
      m.idlePx = nullptr; m.idleImg = -1;
      shot("8-cho-la-roi-het-anh", m); expect({"09:41", "T5 3/12"});
    }
    pl.leave();
  }
  {  // chu chay: sau mot luc cua so khung van khong tran
    Model m = makeModel(true, 0);
    m.page = Page::Notify; m.inside = true; m.detail = true;
    uiSync(m, g_now);
    settle(2500);
    g_ctx = "chu chay sau 2,5 s"; checkTree(); save("6-thongbao-chay-chu");
  }
}

int main(int argc, char** argv) {
  g_out = argc > 1 ? argv[1] : "tests/host/out";
  lv_init();
  g_disp = lv_display_create(W, H);
  lv_display_set_color_format(g_disp, LV_COLOR_FORMAT_RGB565);
  lv_display_set_buffers(g_disp, g_buf1, g_buf2, sizeof g_buf1, LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(g_disp, flush_cb);
  uiInit();
  selfTest();
  glyphSheets();
  uiInit();   // glyphSheets doi man hinh hien tai; dung lai man cua ui
  mainShots();
  extraShots();

  // sheet.png: 30 anh chinh, hang = trang (5), cot = [thuong t0 t1 t2][dai nhat t0 t1 t2], phong 3x
  const int S = 3, GAP = 8, COLS = 6, ROWS = 5;
  const int SW = COLS * (W * S + GAP) + GAP, SH = ROWS * (H * S + GAP) + GAP;
  std::vector<uint8_t> sheet((size_t)SW * SH * 3, 0x30);
  for (int page = 0; page < 5; ++page)
    for (int ld = 0; ld < 2; ++ld)
      for (int th = 0; th < 3; ++th) {
        char name[96];
        std::snprintf(name, sizeof name, "%s-t%d-%s", kPageName[page], th, kDataName[ld]);
        const Shot* s = nullptr;
        for (auto& x : g_shots) if (x.name == name) s = &x;
        if (!s) { report("sheet", "thieu %s", name); continue; }
        int ox = GAP + (ld * 3 + th) * (W * S + GAP), oy = GAP + page * (H * S + GAP);
        for (int y = 0; y < H * S; ++y)
          for (int x = 0; x < W * S; ++x)
            for (int c = 0; c < 3; ++c) sheet[((size_t)(oy + y) * SW + ox + x) * 3 + c] = s->rgb[((y / S) * W + x / S) * 3 + c];
      }
  png::write(g_out + "/sheet.png", sheet, SW, SH);

  // sheet-phu.png: moi anh bo sung (6-*, 7-*, glyph-*), 3x, 6 cot
  std::vector<const Shot*> extra;
  for (auto& x : g_shots) if (x.name[0] == '6' && x.name[1] == '-' ? x.name[2] > '0' && x.name.compare(0, 2, "6-") == 0 : (x.name.compare(0, 2, "7-") == 0 || x.name.compare(0, 6, "glyph-") == 0)) extra.push_back(&x);
  int rows2 = ((int)extra.size() + COLS - 1) / COLS;
  const int SH2 = rows2 * (H * S + GAP) + GAP;
  std::vector<uint8_t> sheet2((size_t)SW * SH2 * 3, 0x30);
  for (size_t i = 0; i < extra.size(); ++i) {
    int ox = GAP + (int)(i % COLS) * (W * S + GAP), oy = GAP + (int)(i / COLS) * (H * S + GAP);
    for (int y = 0; y < H * S; ++y)
      for (int x = 0; x < W * S; ++x)
        for (int c = 0; c < 3; ++c) sheet2[((size_t)(oy + y) * SW + ox + x) * 3 + c] = extra[i]->rgb[((y / S) * W + x / S) * 3 + c];
  }
  png::write(g_out + "/sheet-phu.png", sheet2, SW, SH2);

  // uoc luong RAM: cay doi tuong LVGL cua tung man hinh (host 64-bit; tren board con tro 4 byte nen nho hon ~1/2)
  {
    size_t worst = 0; std::string wn;
    for (int pg = 0; pg < 5; ++pg) for (int ld = 0; ld < 2; ++ld) {
      Model m = makeModel(ld, 0); setupPage(m, pg, ld);
      m.cfg.theme = 1;   // khac man truoc de buoc ve lai
      uiSync(m, g_now); settle();
      size_t b1 = mallinfo2().uordblks;
      lv_obj_clean(lv_screen_active());
      size_t b2 = mallinfo2().uordblks;
      if (b1 - b2 > worst) { worst = b1 - b2; wn = std::string(kPageName[pg]) + "-" + kDataName[ld]; }
      lv_obj_clean(lv_screen_active());
      uiInit();   // xoa trang thai de lan sau luon ve lai
    }
    std::printf("RAM cay doi tuong LVGL (host 64-bit): man nang nhat %zu B (%s)\n", worst, wn.c_str());
  }
  std::printf("render: %d anh PNG, %d kiem tra, %d loi\n", g_png, g_checks, g_fail);
  (void)bad; (void)countChars; (void)hasPrefix;
  return g_fail ? 1 : 0;
}
