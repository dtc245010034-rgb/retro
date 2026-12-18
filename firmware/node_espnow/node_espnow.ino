// Cong tac ESP-NOW chang 7 (ESP32-C6 Super Mini, cam sac rieng): LED WS2812 GPIO8, nut BOOT GPIO9.
// Ghep: dock tra PAIR_HOLD{ch} ngay khi nhan PAIR_REQ; cong tac dung do kenh, khoa kenh do va gui lai PAIR_REQ moi 1 s
// cho den khi co PAIR_OK (dock tra lai PAIR_OK cung khoa trong 10 s sau khi nguoi dung OK) hoac het 60 s.
// Lien lac: moi STATE why=0/1 duoc dock tra PONG ma hoa; khong PONG trong 300 ms = that bai (ack tang MAC khong du).
// Nut: bam < 1 s = bat/tat; giu >= 3 s = ghep (LED nhay xanh duong, toi da 60 s). Da ghep: bao STATE co ma hoa
// moi 10 s va khi doi; tra STATE why=2 (lap seq cua SET) khi nhan lenh; mat lien lac 3 lan lien thi do lai kenh 1..13.
// Goi tin lay tu espnmsg.h cua dock (build.sh chep vao). NVS "node": on, color, dock, lmk, ch.
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <Preferences.h>
#include "espnmsg.h"
#include "espn.h"

static const uint8_t BCAST[6] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
static const uint8_t kRgb[kColorCount][3] = {{255, 255, 255}, {255, 0, 0}, {255, 90, 0}, {255, 200, 0}, {0, 255, 0}, {0, 0, 255}, {160, 0, 255}};
constexpr uint8_t kLedPin = 8, kBtnPin = 9;
constexpr uint32_t kPairMs = 60000, kBeatMs = 10000, kDebounceMs = 30, kLongMs = 3000, kShortMs = 1000;

static Kx g_kx;
static Preferences g_nv;
static uint8_t g_dock[6], g_lmk[16], g_ch = 1;
static bool g_paired = false;
static uint8_t g_on = 0, g_color = 0;
static uint16_t g_seq = 0;
static int g_fail = 0;
static volatile bool g_pong = false;      // da thay PONG / SET ma hoa tu dock
static bool g_inRescan = false;
static uint32_t g_nextRescan = 0; static uint8_t g_backoffIdx = 0;  // lui khi do kenh that bai
static bool g_pairRan = false;            // pair() vua chay (de rescan dung lai)
constexpr uint32_t kPongMs = 300;
static const uint32_t kBackoffMs[3] = {10000, 30000, 60000};
static volatile int g_sendOk = -1;  // -1 cho, 0 loi, 1 dat

// Mot goi nhan dang cho (callback chi chep, loop xu ly). Day thi bo goi moi.
static uint8_t g_rx[kEspnMaxLen]; static volatile int g_rxLen = 0; static uint8_t g_rxMac[6]; static bool g_rxBcast = false;

static void led() {
  const uint8_t* c = kRgb[g_color % kColorCount];
  if (g_on) rgbLedWrite(kLedPin, c[0] / 4, c[1] / 4, c[2] / 4); else rgbLedWrite(kLedPin, 0, 0, 0);
}
static void ledFlash(uint8_t r, uint8_t g, uint8_t b, uint32_t ms) { rgbLedWrite(kLedPin, r, g, b); delay(ms); led(); }

static void onRecv(const esp_now_recv_info_t* info, const uint8_t* d, int n) {
  if (g_rxLen || n <= 0 || n > (int)sizeof g_rx) return;
  memcpy(g_rxMac, info->src_addr, 6);
  g_rxBcast = info->des_addr && (info->des_addr[0] & 1);
  memcpy(g_rx, d, n); g_rxLen = n;
}
static void onSent(const esp_now_send_info_t*, esp_now_send_status_t st) { g_sendOk = st == ESP_NOW_SEND_SUCCESS ? 1 : 0; }

// Lay goi dang cho ra Msg (da qua espnParse: dung ver, dung co, gia tri hop le). false neu khong co/khong hop le.
static bool takeMsg(Msg& m, uint8_t mac[6], bool& bcast) {
  if (!g_rxLen) return false;
  uint8_t buf[kEspnMaxLen]; const int n = g_rxLen;
  memcpy(buf, g_rx, n); memcpy(mac, g_rxMac, 6); bcast = g_rxBcast;
  g_rxLen = 0;
  return espnParse(buf, n, m);
}

static void setCh(uint8_t ch) { esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE); }
static void addDock(uint8_t ch) {
  if (!g_paired) return;  // khong bao gio them peer MAC toan 0
  if (esp_now_is_peer_exist(g_dock)) esp_now_del_peer(g_dock);
  esp_now_peer_info_t p = {}; memcpy(p.peer_addr, g_dock, 6); p.channel = ch; p.ifidx = WIFI_IF_STA; p.encrypt = true; memcpy(p.lmk, g_lmk, 16);
  esp_now_add_peer(&p);
  memset(p.lmk, 0, sizeof p.lmk);
}
static void saveU8(const char* k, uint8_t v) { if (g_nv.getUChar(k, 0xff) != v) g_nv.putUChar(k, v); }  // bot mon flash

// Xu ly goi tu dock da ghep. Chi nhan unicast tu MAC dock.
// Luu y bao mat: dua vao viec IDF bo goi KHONG ma hoa tu MAC cua peer da ma hoa; chua chung minh. Task 29 thu tren phan cung
// ca hai chieu (goi gia khong ma hoa vao cong tac va vao dock). Khong kiem seq: dock khoi dong lai co the seq 0.
static bool sendState(uint8_t why, bool reply = false, uint16_t replySeq = 0);
static void handleRx() {
  Msg m; uint8_t mac[6]; bool bc;
  if (!takeMsg(m, mac, bc)) return;
  if (!g_paired || bc || memcmp(mac, g_dock, 6)) return;
  if (m.type == PONG) { g_pong = true; return; }
  if (m.type == SET) {
    g_pong = true;  // SET giai ma duoc cung la bang chung lien lac
    g_on = m.on; g_color = m.color; saveU8("on", g_on); saveU8("color", g_color); led();
    sendState(WHY_REPLY, true, m.seq);
  }
}

// Gui STATE co ma hoa. reply: tra lenh, lap seq cua SET (co the 0), chi cho ack MAC. Khong reply: cho them PONG ma hoa toi da
// 300 ms (trong luc cho van xu ly SET toi); thanh cong = co PONG. Ack MAC don thuan khong chung minh dock giai ma duoc.
static int g_lastWhy = 0;  // chan doan: 1 = khong ack MAC, 2 = co ack nhung khong PONG
static bool sendState(uint8_t why, bool reply, uint16_t replySeq) {
  if (!g_paired) return false;
  Msg m; m.type = STATE; m.seq = reply ? replySeq : ++g_seq; m.on = g_on; m.color = g_color; m.why = why;
  uint8_t buf[kEspnMaxLen]; const size_t n = espnBuild(m, buf);
  if (!n) return false;
  g_pong = false; g_sendOk = -1;
  if (esp_now_send(g_dock, buf, n) != ESP_OK) return false;
  uint32_t t = millis(); while (g_sendOk < 0 && millis() - t < 100) delay(1);
  if (g_sendOk != 1) { g_lastWhy = 1; return false; }
  if (reply) return true;
  t = millis(); while (!g_pong && millis() - t < kPongMs) { handleRx(); delay(1); }
  if (!g_pong) g_lastWhy = 2;
  return g_pong;
}

static void noteOk() { g_fail = 0; g_backoffIdx = 0; g_nextRescan = millis(); }  // khong de 0: sau ~24,8 ngay phep so sanh co dau se am, chan do kenh
static void buttonTick();
static void rescan() {
  if (!g_paired) return;
  g_inRescan = true; g_pairRan = false;
  uint32_t t0 = millis();
  for (uint8_t ch = 1; ch <= 13; ++ch) {
    setCh(ch); addDock(ch);
    if (sendState(WHY_PERIODIC)) { g_ch = ch; saveU8("ch", ch); Serial.printf("rescan: kenh %u sau %u ms\n", ch, (unsigned)(millis() - t0)); noteOk(); g_inRescan = false; return; }
    buttonTick(); handleRx();  // khong de mat nut / lenh trong luc do kenh
    if (g_pairRan) { g_inRescan = false; return; }
  }
  setCh(g_ch); addDock(g_ch);
  g_nextRescan = millis() + kBackoffMs[g_backoffIdx]; if (g_backoffIdx < 2) ++g_backoffIdx;
  g_inRescan = false;
  Serial.println("rescan: khong thay dock");
}
// 3 that bai lien tiep thi do lai kenh, nhung khong qua mot lan moi g_nextRescan (lui 10/30/60 s).
static void noteFail() {
  if (!g_paired) return;
  if (++g_fail >= 3 && (int32_t)(millis() - g_nextRescan) >= 0) rescan();
}

// Ghep: phat PAIR_REQ; dock tra PAIR_HOLD{ch} thi khoa kenh do va gui lai moi 1 s; cho PAIR_OK; toi da 60 s.
// MAC dock + LMK ghi MOT khoa "pair" (6 + 16 + CRC32): mat dien giua chung khong de MAC moi voi khoa cu.
// Doc kieu cu ("dock" + "lmk") de khong mat ghep sau khi nap ban nay.
#include <esp_rom_crc.h>
static bool savePair() {
  uint8_t b[26]; memcpy(b, g_dock, 6); memcpy(b + 6, g_lmk, 16);
  const uint32_t c = esp_rom_crc32_le(0, b, 22); memcpy(b + 22, &c, 4);
  const bool ok = g_nv.putBytes("pair", b, sizeof b) == sizeof b;
  if (ok) { g_nv.remove("dock"); g_nv.remove("lmk"); }
  memset(b, 0, sizeof b);
  return ok;
}
static bool loadPair() {
  uint8_t b[26];
  if (g_nv.getBytes("pair", b, sizeof b) == sizeof b) {
    uint32_t c; memcpy(&c, b + 22, 4);
    if (c == esp_rom_crc32_le(0, b, 22)) { memcpy(g_dock, b, 6); memcpy(g_lmk, b + 6, 16); memset(b, 0, sizeof b); return true; }
  }
  return g_nv.getBytes("dock", g_dock, 6) == 6 && g_nv.getBytes("lmk", g_lmk, 16) == 16;
}

// PAIR_OK nhan tu MAC dau tien tra loi (TOFU): chap nhan, nhung khi da khoa kenh thi chi nhan tu MAC da gui PAIR_HOLD.
static void pair() {
  Serial.println("ghep: bat dau");
  if (!g_kx.begin()) { Serial.println("ghep: loi khoa"); ledFlash(255, 0, 0, 600); return; }
  bool done = false, locked = false;
  uint8_t lockCh = 0, lockMac[6] = {0};
  const uint32_t t0 = millis();
  g_rxLen = 0;
  // Bo peer dock cu (co ma hoa) truoc khi ghep: IDF bo moi goi KHONG ma hoa tu peer da ma hoa, nen PAIR_HOLD /
  // PAIR_OK cua dock (cung MAC) se khong toi. Ghep that bai thi them lai peer cu (khoa cu van con trong g_lmk).
  if (g_paired && esp_now_is_peer_exist(g_dock)) esp_now_del_peer(g_dock);
  auto listen = [&](uint32_t ms) {
    const uint32_t t = millis();
    while (!done && millis() - t < ms && millis() - t0 < kPairMs) {
      Msg r; uint8_t mac[6]; bool bc;
      if (takeMsg(r, mac, bc) && !bc && r.ch >= 1 && r.ch <= 13) {
        if (r.type == PAIR_HOLD && (!locked || !memcmp(mac, lockMac, 6))) {
          locked = true; lockCh = r.ch; memcpy(lockMac, mac, 6); setCh(lockCh);
        } else if (r.type == PAIR_OK && (!locked || !memcmp(mac, lockMac, 6))) {
          uint8_t lmk[16];
          if (!g_kx.lmk(r.pub, lmk)) { Serial.println("ghep: loi ecdh"); continue; }
          if (g_paired && esp_now_is_peer_exist(g_dock)) esp_now_del_peer(g_dock);
          memcpy(g_dock, mac, 6); memcpy(g_lmk, lmk, 16); memset(lmk, 0, sizeof lmk);
          g_ch = r.ch; g_paired = true; noteOk();
          savePair(); saveU8("ch", g_ch);
          setCh(g_ch); addDock(g_ch);
          Serial.printf("ghep: xong, kenh %u\n", g_ch);
          done = true;
        }
      }
      delay(2);
    }
  };
  uint8_t ch = 0;
  while (!done && millis() - t0 < kPairMs) {
    if (!locked) ch = ch % 13 + 1;
    const uint8_t useCh = locked ? lockCh : ch;
    setCh(useCh);
    Msg r; r.type = PAIR_REQ; r.seq = ++g_seq; memcpy(r.pub, g_kx.pub, 32); r.ch = useCh;
    uint8_t buf[kEspnMaxLen]; const size_t n = espnBuild(r, buf);
    esp_now_send(BCAST, buf, n);
    static bool blink = false; blink = !blink;
    rgbLedWrite(kLedPin, 0, 0, blink ? 60 : 0);
    listen(locked ? 1000 : 150);
  }
  g_kx.end();
  setCh(g_ch);
  if (done) { ledFlash(0, 255, 0, 800); sendState(WHY_PERIODIC); }
  else { Serial.println("ghep: het 60 s"); ledFlash(255, 0, 0, 600); if (g_paired) addDock(g_ch); }
  led();
  g_pairRan = true;
}

// Nut BOOT co chong doi: trang thai chi doi khi on dinh >= 30 ms. Goi tu loop va giua cac buoc do kenh.
static void buttonTick() {
  static bool stable = false, raw = false, longDone = false;
  static uint32_t rawAt = 0, downAt = 0;
  const bool now_raw = digitalRead(kBtnPin) == LOW;
  if (now_raw != raw) { raw = now_raw; rawAt = millis(); }
  if (raw != stable && millis() - rawAt >= kDebounceMs) {
    stable = raw;
    if (stable) { downAt = millis(); longDone = false; }
    else if (!longDone && millis() - downAt < kShortMs) {  // nha: < 1 s = bat/tat; 1..3 s bo qua
      g_on = !g_on; saveU8("on", g_on); led();
      // Dang do kenh thi khong gui (khong dung kenh): STATE ke tiep / khi do xong se mang trang thai moi.
      if (g_paired && !g_inRescan) { if (sendState(WHY_BUTTON)) noteOk(); else noteFail(); }
    }
  }
  if (stable && !longDone && millis() - downAt >= kLongMs) { longDone = true; pair(); }
}

void setup() {
  Serial.begin(115200);
  pinMode(kBtnPin, INPUT_PULLUP);
  g_nv.begin("node", false);
  g_on = g_nv.getUChar("on", 0) ? 1 : 0;
  g_color = g_nv.getUChar("color", 0); if (g_color >= kColorCount) g_color = 0;
  g_ch = g_nv.getUChar("ch", 1); if (g_ch < 1 || g_ch > 13) g_ch = 1;
  g_paired = loadPair();
  led();
  WiFi.mode(WIFI_STA);
  setCh(g_ch);
  if (esp_now_init() != ESP_OK) { Serial.println("esp_now_init loi"); ledFlash(255, 0, 0, 1000); ESP.restart(); }
  esp_now_register_recv_cb(onRecv);
  esp_now_register_send_cb(onSent);
  esp_now_peer_info_t b = {}; memcpy(b.peer_addr, BCAST, 6); b.channel = 0; b.ifidx = WIFI_IF_STA; esp_now_add_peer(&b);
  if (g_paired) { addDock(g_ch); if (!sendState(WHY_PERIODIC)) rescan(); }
  Serial.println(g_paired ? "cong tac: da ghep" : "cong tac: chua ghep (giu BOOT 3 s)");
}

void loop() {
  buttonTick();
  handleRx();  // lenh SET tu dock da ghep
  static uint32_t last = 0;
  if (g_paired && millis() - last > kBeatMs) {
    last = millis();
    if (sendState(WHY_PERIODIC)) noteOk(); else { Serial.printf("loi lien lac: %s\n", g_lastWhy == 1 ? "khong ack MAC" : "khong PONG"); noteFail(); }
  }
  delay(5);
}
