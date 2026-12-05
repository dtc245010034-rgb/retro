// Retro - spike suc chua: LVGL + Wi-Fi STA + BLE + Zigbee coordinator + HTTPS chay cung nhau tren ESP32-C6 N16.
// Muc dich: do heap (trong / thap nhat / khoi lien lon nhat) va do on dinh. KHONG phai firmware san pham.
//
// Bien dich: xem build.sh (FQBN esp32:esp32:esp32c6:ZigbeeMode=zczr,FlashSize=16M,PartitionScheme=custom,
// partitions.csv trong thu muc sketch, lv_conf.h nap bang -DLV_CONF_INCLUDE_SIMPLE -I<thu muc sketch>).
//
// Tat tung phan khi can do to hop (co bien dich, xem build.sh): SPIKE_BLE=0, SPIKE_ZB=0, SPIKE_LVGL=0, SPIKE_WIFI=0.
//
// Serial 115200 (UART0 / CH343), moi dong mot JSON.
//   Vao:  {"cmd":"wifi","ssid":"..","pass":".."}  luu NVS, ket noi. KHONG bao gio in lai SSID/mat khau.
//         {"cmd":"wifi_clear"}  {"cmd":"status"}  {"cmd":"ping"}
//   Ra:   {"evt":"hello",...}  {"evt":"stage",...}  {"evt":"wifi","state":"connected|failed",...}  {"evt":"https",...}
//         moi 5 s: {"heap":trong,"min":thap nhat tu luc khoi dong,"block":khoi lien lon nhat,"up":giay,...cac truong them}
//
// HTTPS: kiem tra chung chi may chu bang bo CA Mozilla cua core (useBuiltinCACertBundle), khong setInsecure.
// Can gio that (NTP) truoc khi kiem tra chung chi, nen HTTPS chi chay sau khi dong bo gio.

#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <esp_system.h>
#include <esp_heap_caps.h>
#include <esp_coexist.h>
#include <nvs.h>
#include <stdarg.h>
#include <time.h>

#ifndef SPIKE_LVGL
#define SPIKE_LVGL 1
#endif
#ifndef SPIKE_WIFI
#define SPIKE_WIFI 1
#endif
#ifndef SPIKE_BLE
#define SPIKE_BLE 1
#endif
#ifndef SPIKE_ZB
#define SPIKE_ZB 1
#endif

#if SPIKE_LVGL
#include <lvgl.h>
#endif
#if SPIKE_WIFI
#include <WiFi.h>
#include <NetworkClientSecure.h>
#include <HTTPClient.h>
#endif
#if SPIKE_BLE
#include <BLE.h>
#endif
#if SPIKE_ZB
#ifndef ZIGBEE_MODE_ZCZR
#error "Can ZigbeeMode=zczr (Tools > Zigbee mode > Zigbee ZCZR) hoac bien dich voi SPIKE_ZB=0"
#endif
#include "Zigbee.h"
#endif

#define FW_VERSION "0.1"

// ---- Chan (giong firmware/retro/retro.ino) ----
constexpr int PIN_SCK = 21, PIN_MOSI = 19, PIN_MISO = 20, PIN_TFT_CS = 18, PIN_TFT_DC = 6, PIN_TFT_RST = 7;
constexpr int PIN_BL = 22;  // den nen, PWM 5 kHz 8 bit
constexpr uint8_t BL_LEVEL = 200;

constexpr uint8_t ZB_CHANNEL = 25;
constexpr uint8_t ZB_EP = 5;
constexpr uint32_t HTTPS_PERIOD_MS = 30000;
constexpr uint32_t HEAP_PERIOD_MS = 5000;
// Open-Meteo, khong can khoa API. Toa do chung (Ha Noi), chi de co du lieu that.
static const char *WEATHER_URL =
  "https://api.open-meteo.com/v1/forecast?latitude=21.03&longitude=105.85&current=temperature_2m,weather_code&timezone=auto";

// ---------------------------------------------------------------- tien ich
static SemaphoreHandle_t outMux;

// Mot dong JSON = mot lan ghi, an toan khi nhieu task cung in.
static void emit(const char *fmt, ...) {
  char b[448];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(b, sizeof b - 1, fmt, ap);
  va_end(ap);
  if (n < 0) return;
  if (n > (int)sizeof b - 2) n = sizeof b - 2;
  b[n++] = '\n';
  xSemaphoreTake(outMux, portMAX_DELAY);
  Serial.write((const uint8_t *)b, n);
  xSemaphoreGive(outMux);
}

static uint32_t hFree() { return ESP.getFreeHeap(); }
static uint32_t hMin() { return ESP.getMinFreeHeap(); }
static uint32_t hBlock() { return ESP.getMaxAllocHeap(); }

static void stage(const char *name) {
  emit("{\"evt\":\"stage\",\"name\":\"%s\",\"heap\":%u,\"min\":%u,\"block\":%u}", name, (unsigned)hFree(), (unsigned)hMin(), (unsigned)hBlock());
}

static const char *resetName() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "poweron";
    case ESP_RST_EXT: return "ext";
    case ESP_RST_SW: return "sw";
    case ESP_RST_PANIC: return "panic";
    case ESP_RST_INT_WDT: return "int_wdt";
    case ESP_RST_TASK_WDT: return "task_wdt";
    case ESP_RST_WDT: return "wdt";
    case ESP_RST_DEEPSLEEP: return "deepsleep";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_USB: return "usb";
    default: return "other";
  }
}

// ---------------------------------------------------------------- trang thai chung
static volatile uint32_t gFrames = 0;      // so khung hinh LVGL da ve xong
static volatile int gZb = 0;               // 0 chua chay, 1 dang chay, 2 loi
static volatile int gBle = 0;              // 0 tat, 1 dang quang ba, 2 loi
static volatile uint32_t gBleConn = 0;
#if SPIKE_WIFI
enum WifiState { W_SCAN, W_CONNECTING, W_UP, W_FAILED };
static volatile WifiState wifiState = W_SCAN;
static volatile uint32_t wDisc = 0, wScanOk = 0, wScanFail = 0;
static volatile int wLastScanN = -1;
static volatile int wLastReason = 0;
static volatile uint32_t hOk = 0, hFail = 0;
static volatile int hCode = 0;
static volatile bool timeOk = false;
static char wSsid[33], wPass[65];
static bool haveCreds = false;
static volatile bool connectRequested = false;
static volatile bool needNtp = false;
static volatile bool wifiReady = false;  // da goi WiFi.mode(); wifiTick() chi chay sau do
static bool failedReported = false;
static uint32_t tConn = 0;
#endif
static Preferences prefs;
// Tat tung phan luc chay (do to hop): {"cmd":"disable","what":"ble zb"} luu NVS roi khoi dong lai; what rong = bat lai het.
static bool rtLvgl = true, rtWifi = true, rtBle = true, rtZb = true;
static bool rtCoex = true;       // goi esp_coex_wifi_i154_enable() (Wi-Fi + 802.15.4 chia song); token "nocoex" de tat
static bool rtRadiosFirst = false;  // token "radiosfirst": Wi-Fi + BLE len truoc Zigbee (de tai hien loi lap mang, xem bao cao)
static char rtOff[32] = "";
static TaskHandle_t hLv = nullptr, hHttp = nullptr;

static const char *wifiName() {
#if SPIKE_WIFI
  if (!rtWifi) return "off";
  switch (wifiState) {
    case W_SCAN: return haveCreds ? "idle" : "scan";
    case W_CONNECTING: return "connecting";
    case W_UP: return "up";
    case W_FAILED: return "failed";
  }
#endif
  return "off";
}

// ---------------------------------------------------------------- LVGL + man hinh
#if SPIKE_LVGL
Adafruit_ST7735 tft(PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST);
constexpr int LV_W = 160, LV_H = 128, LV_BUF_LINES = 16;
static uint8_t lvBuf1[LV_W * LV_BUF_LINES * 2] __attribute__((aligned(4)));
static uint8_t lvBuf2[LV_W * LV_BUF_LINES * 2] __attribute__((aligned(4)));
static lv_obj_t *lblBig, *lblStat, *bar;

static uint32_t lvTick() { return millis(); }

static void lvFlush(lv_display_t *d, const lv_area_t *a, uint8_t *px) {
  uint32_t w = a->x2 - a->x1 + 1, h = a->y2 - a->y1 + 1;
  tft.startWrite();
  tft.setAddrWindow(a->x1, a->y1, w, h);
  tft.writePixels((uint16_t *)px, w * h, true, false);
  tft.endWrite();
  if (lv_display_flush_is_last(d)) gFrames++;
  lv_display_flush_ready(d);
}

static void barAnim(void *o, int32_t v) { lv_bar_set_value((lv_obj_t *)o, v, LV_ANIM_OFF); }

static void cbBig(lv_timer_t *) { lv_label_set_text_fmt(lblBig, "%lu", (unsigned long)((millis() / 100) % 100000)); }

static void cbStat(lv_timer_t *) {
  lv_label_set_text_fmt(lblStat, "wifi %s  zb %d  ble %d\nheap %luk  min %luk\nblk %luk  up %lus", wifiName(), (int)gZb, (int)gBle,
                        (unsigned long)(hFree() / 1024), (unsigned long)(hMin() / 1024), (unsigned long)(hBlock() / 1024),
                        (unsigned long)(millis() / 1000));
}

static void lvUi() {
  lv_obj_t *scr = lv_screen_active();
  lv_obj_set_style_bg_color(scr, lv_color_hex(0x10140F), 0);
  lv_obj_t *t = lv_label_create(scr);
  lv_obj_set_style_text_color(t, lv_color_hex(0xE8DFC8), 0);
  lv_label_set_text(t, "RETRO spike " FW_VERSION);
  lv_obj_align(t, LV_ALIGN_TOP_LEFT, 4, 2);

  lblBig = lv_label_create(scr);
  lv_obj_set_style_text_font(lblBig, &lv_font_montserrat_28, 0);
  lv_obj_set_style_text_color(lblBig, lv_color_hex(0xF2C14E), 0);
  lv_label_set_text(lblBig, "0");
  lv_obj_align(lblBig, LV_ALIGN_TOP_LEFT, 4, 20);

  lv_obj_t *sp = lv_spinner_create(scr);
  lv_obj_set_size(sp, 30, 30);
  lv_obj_align(sp, LV_ALIGN_TOP_RIGHT, -6, 6);

  bar = lv_bar_create(scr);
  lv_obj_set_size(bar, 152, 8);
  lv_obj_align(bar, LV_ALIGN_TOP_LEFT, 4, 58);
  lv_bar_set_range(bar, 0, 100);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, bar);
  lv_anim_set_exec_cb(&a, barAnim);
  lv_anim_set_values(&a, 0, 100);
  lv_anim_set_duration(&a, 1500);
  lv_anim_set_reverse_duration(&a, 1500);
  lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
  lv_anim_start(&a);

  lblStat = lv_label_create(scr);
  lv_obj_set_style_text_color(lblStat, lv_color_hex(0x9CC48A), 0);
  lv_label_set_text(lblStat, "...");
  lv_obj_align(lblStat, LV_ALIGN_TOP_LEFT, 4, 74);

  lv_timer_create(cbBig, 100, nullptr);
  lv_timer_create(cbStat, 1000, nullptr);
}

static void lvTask(void *) {
  for (;;) {
    uint32_t d = lv_timer_handler();
    vTaskDelay(pdMS_TO_TICKS(d < 2 ? 2 : (d > 20 ? 20 : d)));
  }
}

static void lvStart() {
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI);
  tft.initR(INITR_BLACKTAB);
  tft.setRotation(3);  // ngang 160x128, xoay 180 do (man lap nguoc trong vo)
  tft.fillScreen(ST77XX_BLACK);
  ledcAttach(PIN_BL, 5000, 8);
  ledcWrite(PIN_BL, BL_LEVEL);

  lv_init();
  lv_tick_set_cb(lvTick);
  lv_display_t *d = lv_display_create(LV_W, LV_H);
  lv_display_set_flush_cb(d, lvFlush);
  lv_display_set_buffers(d, lvBuf1, lvBuf2, sizeof lvBuf1, LV_DISPLAY_RENDER_MODE_PARTIAL);
  lvUi();
  xTaskCreate(lvTask, "lvgl", 8192, nullptr, 2, &hLv);
}
#endif

// ---------------------------------------------------------------- Wi-Fi + HTTPS
#if SPIKE_WIFI
static void wifiEvent(arduino_event_id_t ev, arduino_event_info_t info) {
  switch (ev) {
    case ARDUINO_EVENT_WIFI_STA_GOT_IP:
      wifiState = W_UP;
      needNtp = true;
      break;
    case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
      wDisc = wDisc + 1;
      wLastReason = info.wifi_sta_disconnected.reason;
      if (wifiState == W_UP) {
        wifiState = W_CONNECTING;
        tConn = millis();
        failedReported = false;
      }
      break;
    default: break;
  }
}

static void wifiBegin() {
  WiFi.disconnect(false);
  WiFi.begin(wSsid, wPass[0] ? wPass : nullptr);
  wifiState = W_CONNECTING;
  tConn = millis();
  failedReported = false;
}

static void wifiTick() {
  if (!wifiReady) return;
  uint32_t now = millis();
  static uint32_t nextScan = 0;
  static bool scanning = false;

  if (scanning) {
    int n = WiFi.scanComplete();
    if (n >= 0) {
      wScanOk = wScanOk + 1;
      wLastScanN = n;
      WiFi.scanDelete();
      scanning = false;
      nextScan = now + 2000;
    } else if (n == WIFI_SCAN_FAILED) {
      wScanFail = wScanFail + 1;
      scanning = false;
      nextScan = now + 2000;
    }
  }

  if (connectRequested && !scanning) {
    connectRequested = false;
    wifiBegin();
  }

  if (!haveCreds) {
    // Chua co mat khau: quet chu dong lien tuc de giu radio Wi-Fi ban cung BLE va Zigbee.
    if (!scanning && now >= nextScan) {
      WiFi.scanNetworks(true, false, false, 300);
      scanning = true;
    }
    return;
  }

  if (wifiState == W_UP) {
    if (needNtp) {
      needNtp = false;
      configTime(0, 0, "pool.ntp.org", "time.google.com");
      emit("{\"evt\":\"wifi\",\"state\":\"connected\",\"rssi\":%d}", (int)WiFi.RSSI());
    }
    if (!timeOk && time(nullptr) > 1700000000) {
      timeOk = true;
      emit("{\"evt\":\"time\",\"ok\":true}");
    }
  } else if (wifiState == W_CONNECTING && !failedReported && now - tConn > 25000) {
    failedReported = true;
    wifiState = W_FAILED;
    emit("{\"evt\":\"wifi\",\"state\":\"failed\",\"reason\":%d}", (int)wLastReason);
  }
}

static void doFetch() {
  uint32_t t0 = millis();
  int code = 0;
  bool ok = false;
  char err[96] = "";
  uint32_t freeTls = 0;
  {
    NetworkClientSecure client;
    client.useBuiltinCACertBundle();  // kiem tra chung chi may chu, khong setInsecure
    client.setHandshakeTimeout(10);  // giay; mac dinh 120 s
    HTTPClient http;
    http.setConnectTimeout(10000);
    http.setTimeout(10000);
    http.setReuse(false);
    if (!http.begin(client, WEATHER_URL)) {
      code = -100;
    } else {
      code = http.GET();
      freeTls = hFree();  // phien TLS dang mo
      if (code == 200) {
        String body = http.getString();
        JsonDocument doc;
        if (!deserializeJson(doc, body) && doc["current"]["temperature_2m"].is<float>()) ok = true;
        else strlcpy(err, "bad body", sizeof err);
      }
      if (code <= 0) client.lastError(err, sizeof err);
      http.end();
    }
  }
  for (char *p = err; *p; p++)
    if (*p == '"' || *p == '\\' || *p < 32) *p = '\'';
  hCode = code;
  if (ok) hOk = hOk + 1;
  else hFail = hFail + 1;
  emit("{\"evt\":\"https\",\"ok\":%d,\"code\":%d,\"ms\":%lu,\"free_tls\":%u,\"min\":%u,\"err\":\"%s\"}", ok ? 1 : 0, code,
       (unsigned long)(millis() - t0), (unsigned)freeTls, (unsigned)hMin(), err);
}

static void httpTask(void *) {
  uint32_t last = 0;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(500));
    if (!haveCreds || wifiState != W_UP || !timeOk) continue;
    if (last && millis() - last < HTTPS_PERIOD_MS) continue;
    last = millis();
    doFetch();
  }
}
#endif

// ---------------------------------------------------------------- BLE
#if SPIKE_BLE
static const BLEUUID SVC_UUID("4fafc201-1fb5-459e-8fcc-c5c9c331914b");
static const BLEUUID CHR_UUID("beb5483e-36e1-4688-b7f5-ea07361b26a8");
static BLECharacteristic bleChr;

static void bleStart() {
  BTStatus st = BLE.begin("Retro");
  if (!st) {
    gBle = 2;
    emit("{\"evt\":\"error\",\"msg\":\"ble begin: %s\"}", st.toString());
    return;
  }
  BLEServer server = BLE.createServer();
  server.onConnect([](BLEServer s, const BLEConnInfo &c) { gBleConn = gBleConn + 1; });
  server.onDisconnect([](BLEServer s, const BLEConnInfo &c, uint8_t reason) { s.startAdvertising(); });
  BLEService svc = server.createService(SVC_UUID);
  bleChr = svc.createCharacteristic(CHR_UUID, BLEProperty::Read | BLEProperty::Write | BLEProperty::Notify, BLEPermission::ReadWriteOpen);
  bleChr.setValue("retro");
  st = server.start();
  if (!st) {
    gBle = 2;
    emit("{\"evt\":\"error\",\"msg\":\"ble server: %s\"}", st.toString());
    return;
  }
  BLEAdvertising adv = BLE.getAdvertising();
  adv.addServiceUUID(SVC_UUID);
  st = adv.start();
  if (!st) {
    gBle = 2;
    emit("{\"evt\":\"error\",\"msg\":\"ble adv: %s\"}", st.toString());
    return;
  }
  gBle = 1;
}
#endif

// ---------------------------------------------------------------- Zigbee
#if SPIKE_ZB
static ZigbeeSwitch zbSwitch(ZB_EP);

static bool zbWipe = false;  // {"cmd":"zb_wipe"}: xoa du lieu Zigbee trong NVS o lan khoi dong sau

static void zbStart() {
  Zigbee.setPrimaryChannelMask(1UL << ZB_CHANNEL);  // phai goi truoc role() (xem ZigbeeCore.h)
  if (!Zigbee.role(ZIGBEE_COORDINATOR, zbWipe)) {
    gZb = 2;
    emit("{\"evt\":\"error\",\"msg\":\"zigbee role\"}");
    return;
  }
  zbSwitch.setManufacturerAndModel("Retro", "RetroSpike");
  zbSwitch.allowMultipleBinding(true);
  Zigbee.addEndpoint(&zbSwitch);
  if (!Zigbee.begin()) {
    gZb = 2;
    emit("{\"evt\":\"error\",\"msg\":\"zigbee begin\"}");
    return;
  }
  gZb = 1;
}

#endif

// ---------------------------------------------------------------- lenh Serial
static void statusLine(const char *evt) {
  nvs_stats_t ns = {};
  nvs_get_stats(nullptr, &ns);  // phan vung "nvs" (128 KB o 0xFD0000): Zigbee (core 4.0.0) va Preferences dung chung
  emit("{\"evt\":\"nvs\",\"used\":%u,\"free\":%u,\"total\":%u}", (unsigned)ns.used_entries, (unsigned)ns.free_entries, (unsigned)ns.total_entries);
#if SPIKE_WIFI
  emit("{\"evt\":\"%s\",\"wifi\":\"%s\",\"rssi\":%d,\"time\":%d,\"hok\":%u,\"hfail\":%u,\"cred\":%d}", evt, wifiName(),
       wifiState == W_UP ? (int)WiFi.RSSI() : 0, timeOk ? 1 : 0, (unsigned)hOk, (unsigned)hFail, haveCreds ? 1 : 0);
#else
  emit("{\"evt\":\"%s\",\"wifi\":\"off\"}", evt);
#endif
}

// Khong bao gio in lai noi dung dong lenh (co the chua mat khau).
static void handleLine(char *line) {
  JsonDocument d;
  DeserializationError e = deserializeJson(d, line);
  memset(line, 0, strlen(line));
  if (e) {
    emit("{\"evt\":\"error\",\"msg\":\"bad json\"}");
    return;
  }
  const char *cmd = d["cmd"] | "";
  if (!strcmp(cmd, "ping")) {
    emit("{\"evt\":\"pong\"}");
  } else if (!strcmp(cmd, "status")) {
    statusLine("status");
  } else if (!strcmp(cmd, "zb_wipe")) {
    prefs.begin("spike", false);
    prefs.putBool("zbwipe", true);
    prefs.end();
    emit("{\"evt\":\"restarting\",\"zb_wipe\":1}");
    delay(200);
    ESP.restart();
  } else if (!strcmp(cmd, "disable")) {
    String w = d["what"] | "";
    prefs.begin("spike", false);
    prefs.putString("off", w);
    prefs.end();
    emit("{\"evt\":\"restarting\",\"off\":\"%s\"}", w.c_str());
    delay(200);
    ESP.restart();
#if SPIKE_WIFI
  } else if (!strcmp(cmd, "wifi")) {
    const char *s = d["ssid"] | "";
    const char *p = d["pass"] | "";
    if (!s[0] || strlen(s) > 32 || strlen(p) > 64) {
      emit("{\"evt\":\"error\",\"msg\":\"ssid/pass khong hop le\"}");
      return;
    }
    strlcpy(wSsid, s, sizeof wSsid);
    strlcpy(wPass, p, sizeof wPass);
    prefs.begin("spike", false);
    prefs.putString("ssid", wSsid);
    prefs.putString("pass", wPass);
    prefs.end();
    haveCreds = true;
    timeOk = false;
    connectRequested = true;
    emit("{\"evt\":\"wifi_saved\"}");
  } else if (!strcmp(cmd, "wifi_clear")) {
    prefs.begin("spike", false);
    prefs.clear();
    prefs.end();
    haveCreds = false;
    wSsid[0] = wPass[0] = 0;
    WiFi.disconnect(false);
    wifiState = W_SCAN;
    emit("{\"evt\":\"wifi_cleared\"}");
#endif
  } else {
    emit("{\"evt\":\"error\",\"msg\":\"unknown cmd\"}");
  }
}

static void pollSerial() {
  static char buf[384];
  static size_t n = 0;
  static bool overflow = false;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') {
      buf[n] = 0;
      if (overflow) emit("{\"evt\":\"error\",\"msg\":\"line too long\"}");
      else if (n) handleLine(buf);
      n = 0;
      overflow = false;
      memset(buf, 0, sizeof buf);
    } else if (c != '\r') {
      if (n < sizeof buf - 1) buf[n++] = c;
      else overflow = true;
    }
  }
}

// ---------------------------------------------------------------- setup / loop
static void heapLine() {
  static uint32_t lastFrames = 0, lastT = 0;
  uint32_t now = millis();
  uint32_t fr = gFrames;
  uint32_t fps = lastT ? (fr - lastFrames) * 1000UL / (now - lastT) : 0;
  lastFrames = fr;
  lastT = now;
  unsigned sLv = hLv ? uxTaskGetStackHighWaterMark(hLv) : 0;
  unsigned sHt = hHttp ? uxTaskGetStackHighWaterMark(hHttp) : 0;
  unsigned sLp = uxTaskGetStackHighWaterMark(nullptr);
#if SPIKE_WIFI
  emit("{\"heap\":%u,\"min\":%u,\"block\":%u,\"up\":%lu,\"wifi\":\"%s\",\"rssi\":%d,\"disc\":%u,\"scan\":%u,\"scanfail\":%u,\"nets\":%d,"
       "\"time\":%d,\"hok\":%u,\"hfail\":%u,\"hcode\":%d,\"zb\":%d,\"ble\":%d,\"bconn\":%u,\"fps\":%u,\"stk\":[%u,%u,%u]}",
       (unsigned)hFree(), (unsigned)hMin(), (unsigned)hBlock(), (unsigned long)(now / 1000), wifiName(),
       wifiState == W_UP ? (int)WiFi.RSSI() : 0, (unsigned)wDisc, (unsigned)wScanOk, (unsigned)wScanFail, (int)wLastScanN, timeOk ? 1 : 0,
       (unsigned)hOk, (unsigned)hFail, (int)hCode, (int)gZb, (int)gBle, (unsigned)gBleConn, (unsigned)fps, sLv, sHt, sLp);
#else
  emit("{\"heap\":%u,\"min\":%u,\"block\":%u,\"up\":%lu,\"wifi\":\"off\",\"zb\":%d,\"ble\":%d,\"bconn\":%u,\"fps\":%u,\"stk\":[%u,%u,%u]}",
       (unsigned)hFree(), (unsigned)hMin(), (unsigned)hBlock(), (unsigned long)(now / 1000), (int)gZb, (int)gBle, (unsigned)gBleConn,
       (unsigned)fps, sLv, sHt, sLp);
#endif
}

// Thu tu khoi tao cac radio. Mac dinh Zigbee truoc (lap mang xong roi moi bat Wi-Fi + BLE): do duoc la thu tu duy nhat
// lap mang Zigbee thanh cong khi Wi-Fi/BLE cung chay. Chay trong task rieng vi Zigbee.begin() chan toi 30 s.
static void startWifi() {
#if SPIKE_WIFI
  if (!rtWifi) return;
  WiFi.persistent(false);  // khong de IDF tu luu SSID/mat khau; ban duy nhat nam trong NVS "spike"
  WiFi.onEvent(wifiEvent);
  WiFi.mode(WIFI_STA);
  if (haveCreds) wifiBegin();
  wifiReady = true;
  stage("wifi");
#endif
}

static void startBle() {
#if SPIKE_BLE
  if (!rtBle) return;
  bleStart();
  stage("ble");
#endif
}

static void startZb() {
#if SPIKE_ZB
  if (!rtZb) return;
  zbStart();
  stage("zigbee");
#endif
}

static void radioTask(void *) {
#if SPIKE_WIFI && SPIKE_ZB && CONFIG_ESP_COEX_SW_COEXIST_ENABLE && CONFIG_SOC_IEEE802154_SUPPORTED
  if (rtCoex && rtWifi && rtZb) {  // Arduino core khong tu goi ham nay; thieu no thi Wi-Fi quet khong thay mang nao khi Zigbee chay
    esp_err_t ce = esp_coex_wifi_i154_enable();
    emit("{\"evt\":\"coex\",\"wifi_i154\":\"%s\"}", esp_err_to_name(ce));
  }
#endif
  if (rtRadiosFirst) {
    startWifi();
    startBle();
    startZb();
  } else {
    startZb();
    startWifi();
    startBle();
  }
  vTaskDelete(nullptr);
}

void setup() {
  Serial.setRxBufferSize(512);
  Serial.begin(115200);
  outMux = xSemaphoreCreateMutex();

  prefs.begin("spike", false);  // doc/ghi de khong sinh loi NOT_FOUND o lan chay dau
  String s = prefs.getString("ssid", ""), p = prefs.getString("pass", "");
  String off = prefs.getString("off", "");
#if SPIKE_ZB
  zbWipe = prefs.getBool("zbwipe", false);
  if (zbWipe) prefs.remove("zbwipe");
#endif
  prefs.end();
  strlcpy(rtOff, off.c_str(), sizeof rtOff);
  rtLvgl = SPIKE_LVGL && off.indexOf("lvgl") < 0;
  rtWifi = SPIKE_WIFI && off.indexOf("wifi") < 0;
  rtBle = SPIKE_BLE && off.indexOf("ble") < 0;
  rtZb = SPIKE_ZB && off.indexOf("zb") < 0;
  rtRadiosFirst = off.indexOf("radiosfirst") >= 0;
  rtCoex = off.indexOf("nocoex") < 0;
#if SPIKE_WIFI
  if (s.length() && s.length() < sizeof wSsid && p.length() < sizeof wPass) {
    strlcpy(wSsid, s.c_str(), sizeof wSsid);
    strlcpy(wPass, p.c_str(), sizeof wPass);
    haveCreds = true;
  }
#endif
  s = "";
  p = "";

  delay(200);
  emit("{\"evt\":\"hello\",\"device\":\"spike_radio\",\"fw\":\"%s\",\"reset\":\"%s\",\"lvgl\":%d,\"wifi\":%d,\"ble\":%d,\"zb\":%d,\"off\":\"%s\"}",
       FW_VERSION, resetName(), rtLvgl, rtWifi, rtBle, rtZb, rtOff);
  stage("base");

#if SPIKE_LVGL
  if (rtLvgl) {
    lvStart();
    stage("lvgl");
  }
#endif

  xTaskCreate(radioTask, "radio_init", 10240, nullptr, 3, nullptr);

#if SPIKE_WIFI
  if (rtWifi) {
    xTaskCreate(httpTask, "https", 12288, nullptr, 1, &hHttp);
    stage("tasks");
  }
#endif
}

void loop() {
  static uint32_t lastHeap = 0;
  pollSerial();
#if SPIKE_WIFI
  if (rtWifi) wifiTick();
#endif
  if (millis() - lastHeap >= HEAP_PERIOD_MS) {
    lastHeap = millis();
    heapLine();
  }
  delay(20);
}
