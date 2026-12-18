// Spike chang 7, phia cong tac (ESP32-C6 Super Mini, cam sac rieng): LED WS2812 GPIO8, nut BOOT GPIO9.
// Bam nhanh: bat/tat. Giu 3 s: ghep (do kenh 1..13, gui khoa cong khai, nhan khoa cua dock, tinh LMK).
// Da ghep: bao trang thai co ma hoa moi 10 s va khi doi; mat lien lac 3 lan lien thi do lai kenh.
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <Preferences.h>
#include "espn.h"

static const uint8_t BCAST[6] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
static const uint8_t kColors[7][3] = {{255, 255, 255}, {255, 0, 0}, {255, 90, 0}, {255, 200, 0}, {0, 255, 0}, {0, 0, 255}, {160, 0, 255}};
static Kx g_kx;
static Preferences g_nv;
static uint8_t g_dock[6], g_lmk[16], g_ch = 1; static bool g_paired = false;
static uint8_t g_on = 0, g_color = 0; static uint16_t g_seq = 0;
static volatile int g_sendOk = -1;  // -1 cho, 0 loi, 1 dat
static uint8_t g_rx[64]; static volatile int g_rxLen = 0; static uint8_t g_rxMac[6];
static int g_fail = 0;

static void led() {
  const uint8_t* c = kColors[g_color % 7];
  if (g_on) rgbLedWrite(8, c[0] / 4, c[1] / 4, c[2] / 4); else rgbLedWrite(8, 0, 0, 0);
}
static void onRecv(const esp_now_recv_info_t* info, const uint8_t* d, int n) {
  if (g_rxLen || n > (int)sizeof g_rx) return;
  memcpy(g_rxMac, info->src_addr, 6); memcpy(g_rx, d, n); g_rxLen = n;
}
static void onSent(const esp_now_send_info_t*, esp_now_send_status_t st) { g_sendOk = st == ESP_NOW_SEND_SUCCESS ? 1 : 0; }

static void setCh(uint8_t ch) { esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE); }
static void addDock(uint8_t ch) {
  if (esp_now_is_peer_exist(g_dock)) esp_now_del_peer(g_dock);
  esp_now_peer_info_t p = {}; memcpy(p.peer_addr, g_dock, 6); p.channel = ch; p.ifidx = WIFI_IF_STA; p.encrypt = true; memcpy(p.lmk, g_lmk, 16);
  esp_now_add_peer(&p);
}
// gui trang thai, cho ack tang MAC (co ma hoa nen dock khong giai duoc thi coi nhu khong toi)
static bool sendState(uint8_t why, uint16_t seq) {
  if (!g_paired) return false;
  StateMsg s; s.h.type = M_STATE; s.h.seq = seq ? seq : ++g_seq; s.on = g_on; s.color = g_color; s.why = why;
  g_sendOk = -1;
  if (esp_now_send(g_dock, (uint8_t*)&s, sizeof s) != ESP_OK) return false;
  uint32_t t = millis(); while (g_sendOk < 0 && millis() - t < 100) delay(1);
  return g_sendOk == 1;
}
static void rescan() {
  uint32_t t0 = millis();
  for (uint8_t ch = 1; ch <= 13; ++ch) {
    setCh(ch); addDock(ch);
    if (sendState(0, 0)) { g_ch = ch; g_nv.putUChar("ch", ch); Serial.printf("rescan: kenh %u sau %u ms\n", ch, (unsigned)(millis() - t0)); g_fail = 0; return; }
  }
  setCh(g_ch); addDock(g_ch);
  Serial.println("rescan: khong thay dock");
}

static void pair() {
  Serial.println("ghep: bat dau");
  g_kx.begin();
  for (int round = 0; round < 4 && !g_paired; ++round)
    for (uint8_t ch = 1; ch <= 13; ++ch) {
      setCh(ch);
      PairMsg m; m.h.type = M_PAIR_REQ; m.h.seq = ++g_seq; memcpy(m.pub, g_kx.pub, 32); m.ch = ch;
      esp_now_send(BCAST, (uint8_t*)&m, sizeof m);
      rgbLedWrite(8, 0, 0, (ch & 1) ? 60 : 0);
      uint32_t t = millis();
      while (millis() - t < 150) {
        if (g_rxLen == sizeof(PairMsg) && ((Hdr*)g_rx)->type == M_PAIR_OK) {
          PairMsg ok; memcpy(&ok, g_rx, sizeof ok); memcpy(g_dock, g_rxMac, 6); g_rxLen = 0;
          if (!g_kx.lmk(ok.pub, g_lmk)) { Serial.println("ghep: loi ecdh"); return; }
          g_ch = ok.ch; g_paired = true;
          g_nv.putBytes("dock", g_dock, 6); g_nv.putBytes("lmk", g_lmk, 16); g_nv.putUChar("ch", g_ch);
          addDock(g_ch);
          Serial.printf("ghep: xong, kenh %u\n", g_ch);
          break;
        }
        g_rxLen = 0; delay(2);
      }
      if (g_paired) break;
    }
  setCh(g_ch);
  led();
  if (g_paired) sendState(0, 0);
}

void setup() {
  Serial.begin(115200);
  pinMode(9, INPUT_PULLUP);
  g_nv.begin("node", false);
  g_on = g_nv.getUChar("on", 0); g_color = g_nv.getUChar("color", 0); g_ch = g_nv.getUChar("ch", 1);
  g_paired = g_nv.getBytes("dock", g_dock, 6) == 6 && g_nv.getBytes("lmk", g_lmk, 16) == 16;
  led();
  WiFi.mode(WIFI_STA);
  setCh(g_ch);
  esp_now_init();
  esp_now_register_recv_cb(onRecv);
  esp_now_register_send_cb(onSent);
  esp_now_peer_info_t b = {}; memcpy(b.peer_addr, BCAST, 6); b.channel = 0; b.ifidx = WIFI_IF_STA; esp_now_add_peer(&b);
  if (g_paired) { addDock(g_ch); if (!sendState(0, 0)) rescan(); }
}

void loop() {
  // nut BOOT: nhan nha < 1 s = bat/tat, giu >= 3 s = ghep
  static uint32_t down = 0;
  bool pressed = digitalRead(9) == LOW;
  if (pressed && !down) down = millis();
  if (!pressed && down) {
    uint32_t held = millis() - down; down = 0;
    if (held >= 3000) pair();
    else if (held >= 30) { g_on = !g_on; g_nv.putUChar("on", g_on); led(); if (!sendState(1, 0) && ++g_fail >= 3) rescan(); }
  }
  if (g_rxLen) {
    if (g_paired && !memcmp(g_rxMac, g_dock, 6) && g_rxLen == sizeof(SetMsg) && ((Hdr*)g_rx)->type == M_SET) {
      SetMsg m; memcpy(&m, g_rx, sizeof m); g_rxLen = 0;
      g_on = m.on; g_color = m.color % 7; g_nv.putUChar("on", g_on); g_nv.putUChar("color", g_color); led();
      sendState(2, m.h.seq);
    } else g_rxLen = 0;
  }
  static uint32_t last = 0;
  if (g_paired && millis() - last > 10000) {
    last = millis();
    if (sendState(0, 0)) g_fail = 0; else if (++g_fail >= 3) rescan();
  }
  delay(5);
}
