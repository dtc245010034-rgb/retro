#ifdef ARDUINO
#include "app.h"
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <lvgl.h>
#include <cmath>
#include <ctime>
#include "ble.h"
#include "board.h"
#include "espnow.h"
#include "fetch.h"
#include "idleplay.h"
#include "imgstore.h"
#include "model.h"
#include "net.h"
#include "proto.h"
#include "settings.h"
#include "text.h"
#include "ui.h"
#include "uiact.h"
#include "weather.h"

// UART0 qua chip CH343 (cong USB co chip, khong phai cong USB native). Toc do theo spec muc 5.
static constexpr uint32_t kBaud = 921600;
static constexpr uint32_t kSaveDelayMs = 2000;   // luu cai dat sau 2 s khong doi
static constexpr uint32_t kSaveRetryMs = 30000;  // luu NVS loi: thu lai sau 30 s
static constexpr uint32_t kSaveErrMax = 5;       // toi da 5 lan loi lien tiep roi bo
static constexpr uint32_t kSenseMs = 2000;       // doc DHT11 moi 2 s
static constexpr int kSenseFailMax = 3;          // DHT11 hay loi le: 3 lan lien thi moi hien "--"
static constexpr size_t kRxPerLoop = 4096;       // byte doc toi da moi vong, de UI khong dung

static Model g_m;
static WifiMgr g_wifi;
static LineReader g_rx;
static void heapQuery(uint32_t& f, uint32_t& mb) {
  f = esp_get_free_heap_size();
  mb = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
}
static IdlePlayer g_play(nullptr, nullptr, heapQuery);  // phat anh o man cho; chi giu bo dem + file mo khi dang o man cho
static ImgStore g_img;  // kho anh LittleFS; chua gan duoc thi cac lenh img_* tra "no fs"
// Thoi tiet: dieu phoi (WxFlow: lich, khu vuc, ma yeu cau, han chot 60 s). g_fetchOk = false khi task HTTPS khong tao duoc.
static WxFlow g_wx;
static bool g_fetchOk = false;
static std::string g_wxCity;
static bool g_saveDue = false;
static uint32_t g_saveErr = 0;                   // so lan luu loi lien tiep (0 = tot), bao trong "status"
static uint32_t g_changedAt = 0;
static uint32_t g_uiUs = 0, g_drawUs = 0;        // lon nhat tu lan "status" truoc

// Hai bo dem 20 dong (2 x 6,4 KB), ve tung phan.
static uint16_t g_buf1[160 * 20], g_buf2[160 * 20];

static void flushCb(lv_display_t* d, const lv_area_t* a, uint8_t* px) {
  const uint32_t n = (uint32_t)lv_area_get_width(a) * (uint32_t)lv_area_get_height(a);
  lv_draw_rgb565_swap(px, n);  // ST7735 nhan byte cao truoc
  boardPush(a->x1, a->y1, a->x2, a->y2, (const uint16_t*)px);
  lv_display_flush_ready(d);
}

static uint32_t tickCb() { return millis(); }

static ChanGate g_gate;  // cong gac kenh USB/BLE

struct Host : ProtoHost {
  void beep(uint16_t ms) override { boardBeep(ms); }
  void settingsChanged() override {
    boardBacklight(g_m.cfg.brightness);
    g_saveDue = true;
    g_saveErr = 0;  // doi moi: dem lai tu dau
    g_changedAt = millis();
  }
  WifiMgr& wifi() override { return g_wifi; }
  ImgStore& img() override { return g_img; }
  ChanGate& gate() override { return g_gate; }
  bool wifiScan() override { return netScan(g_wifi.enabled()); }
  Stats stats() override {
    Stats s;
    s.heap = esp_get_free_heap_size();
    s.minHeap = esp_get_minimum_free_heap_size();
    s.maxBlock = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
    s.up = millis() / 1000;
    s.uiUs = g_uiUs;
    s.drawUs = g_drawUs;
    s.saveErr = g_saveErr;
    s.fetchStack = fetchStackFree();
    g_uiUs = g_drawUs = 0;
    return s;
  }
};
static Host g_host;

// Tat BLE: phien tai cua BLE dang do thi huy (file tam xoa, anh cu con nguyen), roi tra bo nho.
static void bleShutdown() {
  if (g_gate.held() && g_gate.owner() == Chan::Ble) {
    g_img.abort();
    g_gate.ended();
  }
  bleStop();
  g_m.env.ble = BleInfo();
}

// BLE chi bat khi dang o trang Cai dat > Anh tu dien thoai va khong o man cho; het dieu kien la tat (roi trang, vao man cho,
// addNote doi trang). Bat khong du heap: trang hien "Khong du bo nho".
static void bleControl(UiAct::Kind act, uint32_t now) {
  const bool want = g_m.page == Page::Settings && g_m.inside && g_m.sub == 2 && !g_m.idle;
  if (act == UiAct::BleOff || (bleActive() && !want)) bleShutdown();
  if (act == UiAct::BleOn && want && !bleActive()) {
    g_m.env.ble = BleInfo();
    if (bleStart()) g_m.env.ble.state = BleState::Waiting;
    else g_m.env.ble.state = BleState::NoMem;
  }
  if (!want && !bleActive() && g_m.env.ble.state != BleState::Off) g_m.env.ble = BleInfo();  // roi trang: xoa NoMem
  if (bleActive()) bleLoop(g_m, g_host, now);
}

static void sendLine(const std::string& s) {
  Serial.write((const uint8_t*)s.data(), s.size());
  Serial.write('\n');
}

// So sanh co dau: moc nay ghi bang millis() moi, co the sau "now" dau vong lap.
static uint32_t g_lastRxMs = 0;

static void pollSerial(uint32_t now) {
  size_t budget = kRxPerLoop;
  while (budget-- && Serial.available() > 0) {
    const int c = Serial.read();
    if (c < 0) break;
    g_lastRxMs = millis();
    switch (g_rx.feed((char)c)) {
      case LineReader::Res::Line: sendLine(handleLine(g_rx.line(), g_m, g_host, now)); break;
      case LineReader::Res::TooLong: sendLine(tooLongReply()); break;
      case LineReader::Res::None: break;
    }
  }
}

// Thu vien DHT tat ngat vai ms khi doc: FIFO UART 128 byte o 921600 baud tran trong ~1.4 ms,
// nen chi doc cam bien khi cong USB da yen kRxQuietMs.
// Neu USB ban lien tuc (host gui khong ngung) thi DHT bi bo doi mai: qua kSenseStarveMs chua doc duoc lan nao
// thi doc bat chap, chap nhan co the rot byte (lenh co id nen host gui lai duoc).
static constexpr uint32_t kRxQuietMs = 300;
static constexpr uint32_t kSenseStarveMs = 10000;

static void pollSense(uint32_t now) {
  static uint32_t last = 0;
  static int fails = 0;
  static bool first = true;
  if (g_img.uploading()) return;  // DHT tat ngat vai ms: khong doc khi dang nhan anh (ngan gioi han 30 s cua phien tai)
  const bool starved = (int32_t)(now - last) >= (int32_t)kSenseStarveMs;  // last = lan doc gan nhat (ke ca loi)
  if (!starved && ((int32_t)(now - g_lastRxMs) < (int32_t)kRxQuietMs || Serial.available() > 0)) return;
  if (!first && (int32_t)(now - last) < (int32_t)kSenseMs) return;
  first = false;
  last = now;
  float t, h;
  boardSense(t, h);
  if (std::isnan(t)) {
    if (++fails >= kSenseFailMax) { g_m.temp = NAN; g_m.hum = NAN; }
  } else {
    fails = 0;
    g_m.temp = t;
    g_m.hum = h;
  }
}

// Moi vong: doi khu vuc -> lay ngay (doi ten thi chi cap nhat ten); qua 60 s chua co ket qua -> loi + lui lich;
// den han + co mang + co gio he thong (can cho kiem chung chi) + task ranh -> gui yeu cau; co ket qua -> parse.
// Loi thi giu so cu (parseOpenMeteo khong dong vao Weather khi false). Ket qua tre/cu bi bo theo ma yeu cau.
static void pollWeather(uint32_t now) {
  if (!g_fetchOk) return;
  const Settings& c = g_m.cfg;
  if (g_wx.setRegion(c.lat, c.lon)) g_m.env.wx.valid = false;  // khu vuc doi: so cu khong con dung, hien dang tai
  if (c.city != g_wxCity) { g_wxCity = c.city; g_m.env.wx.city = cleanText(c.city, 24); }
  FetchResult r;
  if (fetchPoll(r) && g_wx.accept(r.id)) {
    Weather w = g_m.env.wx;
    const bool ok = r.status == 200 && parseOpenMeteo(fetchBody(), r.len, w);
    if (ok) {
      w.city = cleanText(c.city, 24);
      w.updated = g_m.timeSrc.valid() ? hhmm(toLocal(g_m.timeSrc.epochAt(now)).minutes) : std::string();
      w.fetchedAt = g_m.timeSrc.valid() ? (uint32_t)g_m.timeSrc.epochAt(now) : 0;
      g_m.env.wx = w;
    }
    g_wx.finish(ok, now);
  }
  g_wx.timedOut(now);  // sau khi nhan ket qua: ket qua den dung vong het han van duoc dung
  const bool can = g_m.env.wifi && g_m.timeSrc.valid() && time(nullptr) >= 1700000000 && !fetchBusy();  // TLS can dong ho he thong (NTP), ban "Cap nhat" can timeSrc;
  if (g_wx.shouldSend(now, can)) {
    const uint32_t id = g_wx.nextId();
    if (fetchRequest(openMeteoUrl(c.lat, c.lon).c_str(), id)) g_wx.sent(now);
  }
}

// Vao man cho thi cap bo dem + mo anh; ra thi tra het. Moi vong toi da giai mot khung.
static void pollIdle(uint32_t now) {
  static bool in = false;
  // Doc flash tat cache -> ngat UART bi hoan, FIFO 128 byte tran va rot byte: khong doc anh khi dang nhan anh.
  if (g_m.idle && !in && !g_img.uploading()) {
    in = true;
    g_play.enter(g_img, now);
    if (g_play.active()) ++g_m.idleSeq;
  } else if (!g_m.idle && in) {
    in = false;
    g_play.leave();
  } else if (in && !g_img.uploading() && g_play.tick(now)) {
    ++g_m.idleSeq;
  }
  const bool on = in && g_play.active();
  g_m.idlePx = on ? g_play.pixels() : nullptr;
  g_m.idleImg = on ? g_play.file() : -1;
}

void appSetup() {
  Serial.setRxBufferSize(8192);  // du cho mot loat lenh trong luc dang ve man
  Serial.begin(kBaud);
  boardInit();
  clearSpikeNvs();
  g_m.cfg = loadSettings();
  boardBacklight(g_m.cfg.brightness);
  netInit(g_wifi);
  g_fetchOk = fetchInit();
  if (!espnStart(0)) {}  // sau netInit (Wi-Fi o che do STA); kenh luu lan cuoi, roi theo router. Loi thi espnLoop tu thu lai

  g_wifi.setEnabled(g_m.cfg.wifi, millis());

  lv_init();
  lv_tick_set_cb(tickCb);
  lv_display_t* d = lv_display_create(160, 128);
  lv_display_set_color_format(d, LV_COLOR_FORMAT_RGB565);
  lv_display_set_flush_cb(d, flushCb);
  lv_display_set_buffers(d, g_buf1, g_buf2, sizeof g_buf1, LV_DISPLAY_RENDER_MODE_PARTIAL);
  uiInit();
  g_m.lastInput = millis();

  if (g_m.cfg.sound) boardBeep(60);
  sendLine(helloEvent());
}

void appLoop() {
  const uint32_t now = millis();
  pollSerial(now);

  Key k;
  UiAct::Kind bleAct = UiAct::None;
  while (boardKey(k, now)) {
    if (g_m.cfg.sound && !g_m.idle) boardBeep(12);
    g_m.press(k, now);
    const UiAct::Kind ak = g_m.act.kind;
    const UiAct ua = g_m.act;  // applyUiAct xoa act: giu ban sao cho ESP-NOW
    if (applyUiAct(g_m, g_wifi, now)) g_host.settingsChanged();  // moi phim mot lan: khong mat viec
    espnAct(ua, now);
    bleAct = ak == UiAct::BleOn || ak == UiAct::BleOff ? ak : bleAct;  // BleOff/BleOn lien tiep: lay cai moi nhat
  }
  syncNets(g_m, g_wifi);  // ke ca khi USB them/quen mang
  pollSense(now);
  netLoop(g_wifi, g_m.env, g_m.timeSrc, now, sendLine);
  pollWeather(now);
  espnLoop(g_m, now, !g_img.uploading());
  if (g_m.pairOpen) g_m.lastInput = now;  // dang ghep thiet bi: khong vao man cho
  g_img.tick(now);
  if (g_gate.held() && !g_img.uploading()) g_gate.ended();  // ImgStore tu huy phien (30 s khong chunk): nha cong gac
  bleControl(bleAct, now);
  // Dang nhan anh la dang dung dock: khong vao man cho (hoat anh la roi an CPU, nhan cham ~30%).
  if (g_img.uploading()) g_m.lastInput = now;
  g_m.tick(now);
  pollIdle(now);

  // Ghi NVS cung ghi flash (tat cache, rot byte UART): hoan khi dang nhan anh, gui xong moi luu.
  if (g_saveDue && !g_img.uploading() && (int32_t)(now - g_changedAt) >= (int32_t)kSaveDelayMs) {
    if (saveSettings(g_m.cfg)) {
      g_saveDue = false;
      g_saveErr = 0;
    } else if (++g_saveErr >= kSaveErrMax) {
      g_saveDue = false;  // bo cuoc; g_saveErr van de bao trong "status" toi khi co lan doi moi
    } else {
      g_changedAt = now + kSaveRetryMs - kSaveDelayMs;  // lan thu lai cach 30 s
    }
  }

  // Gan LittleFS sau khi da ve khung dau va gui hello: lan khoi dong dau phai dinh dang partition (co the vai giay).
  // Den luc xong, img_* tra "no fs".
  static uint8_t fsStep = 0;
  if (fsStep < 3 && ++fsStep == 3)
    if (ImgFs* fs = imgFsMount()) g_img.begin(*fs);

  uint32_t t0 = micros();
  uiSync(g_m, now);
  uint32_t t1 = micros();
  lv_timer_handler();
  uint32_t t2 = micros();
  if (t1 - t0 > g_uiUs) g_uiUs = t1 - t0;
  if (t2 - t1 > g_drawUs) g_drawUs = t2 - t1;
  if (!blePending()) delay(2);
}
#endif
