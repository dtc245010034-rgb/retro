// Spike chang 7, phia dock: ESP-NOW o kenh co dinh (gia lap kenh router), ghep bang X25519, gui lenh co ma hoa.
// Lenh Serial (921600): "pair" mo cua so ghep 60 s; "set <0|1> <mau 0..6>"; "ping"; "heap".
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include "espn.h"

static const uint8_t kCh = 6;
static const uint8_t BCAST[6] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
static Kx g_kx;
static uint8_t g_peer[6]; static bool g_has = false;
static volatile uint32_t g_pairUntil = 0;
static uint16_t g_seq = 0;
static uint32_t g_setAt = 0; static uint16_t g_setSeq = 0;
// goi nhan tu callback (task Wi-Fi) chuyen sang loop
static uint8_t g_rx[64]; static volatile int g_rxLen = 0; static uint8_t g_rxMac[6]; static volatile bool g_rxEnc = false;

static void onRecv(const esp_now_recv_info_t* info, const uint8_t* d, int n) {
  if (g_rxLen || n > (int)sizeof g_rx) return;
  memcpy(g_rxMac, info->src_addr, 6); memcpy(g_rx, d, n); g_rxLen = n;
}
static void heap(const char* t) {
  Serial.printf("{\"evt\":\"heap\",\"tag\":\"%s\",\"free\":%u,\"min\":%u}\n", t, (unsigned)esp_get_free_heap_size(), (unsigned)esp_get_minimum_free_heap_size());
}

void setup() {
  Serial.begin(921600);
  delay(300);
  heap("boot");
  WiFi.mode(WIFI_STA);
  esp_wifi_set_channel(kCh, WIFI_SECOND_CHAN_NONE);
  if (esp_now_init() != ESP_OK) Serial.println("{\"evt\":\"err\",\"msg\":\"esp_now_init\"}");
  esp_now_register_recv_cb(onRecv);
  esp_now_peer_info_t b = {}; memcpy(b.peer_addr, BCAST, 6); b.channel = kCh; b.ifidx = WIFI_IF_STA; esp_now_add_peer(&b);
  Serial.printf("{\"evt\":\"hello\",\"device\":\"spike_espnow_dock\",\"mac\":\"%s\",\"ch\":%u,\"kx\":%s}\n", WiFi.macAddress().c_str(), kCh, g_kx.begin() ? "true" : "false");
  heap("after_init");
}

static void handleRx() {
  if (!g_rxLen) return;
  uint8_t d[64]; uint8_t mac[6]; int n = g_rxLen; memcpy(d, g_rx, n); memcpy(mac, g_rxMac, 6); g_rxLen = 0;
  if (n < (int)sizeof(Hdr)) return;
  const Hdr* h = (const Hdr*)d;
  if (h->type == M_PAIR_REQ && n == sizeof(PairMsg)) {
    if ((int32_t)(g_pairUntil - millis()) <= 0) { Serial.println("{\"evt\":\"pair_ignored\"}"); return; }
    const PairMsg* m = (const PairMsg*)d;
    uint8_t lmk[16];
    if (!g_kx.lmk(m->pub, lmk)) { Serial.println("{\"evt\":\"err\",\"msg\":\"ecdh\"}"); return; }
    // tra khoa cong khai cua dock qua broadcast (khong ma hoa), roi them peer co LMK
    PairMsg ok; ok.h.type = M_PAIR_OK; ok.h.seq = ++g_seq; memcpy(ok.pub, g_kx.pub, 32); ok.ch = kCh;
    esp_now_peer_info_t p = {}; memcpy(p.peer_addr, mac, 6); p.channel = kCh; p.ifidx = WIFI_IF_STA; p.encrypt = false;
    if (esp_now_is_peer_exist(mac)) esp_now_del_peer(mac);
    esp_now_add_peer(&p);
    esp_now_send(mac, (uint8_t*)&ok, sizeof ok);
    delay(30);
    esp_now_del_peer(mac);
    p.encrypt = true; memcpy(p.lmk, lmk, 16); memset(lmk, 0, 16);
    esp_err_t e = esp_now_add_peer(&p);
    memcpy(g_peer, mac, 6); g_has = (e == ESP_OK); g_pairUntil = millis();
    Serial.printf("{\"evt\":\"paired\",\"mac\":\"%02x:%02x:%02x:%02x:%02x:%02x\",\"ok\":%s}\n", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], e == ESP_OK ? "true" : "false");
    heap("paired");
  } else if (h->type == M_STATE && n == sizeof(StateMsg)) {
    if (!g_has || memcmp(mac, g_peer, 6)) { Serial.println("{\"evt\":\"state_from_stranger\"}"); return; }
    const StateMsg* s = (const StateMsg*)d;
    uint32_t lat = (s->why == 2 && s->h.seq == g_setSeq) ? millis() - g_setAt : 0;
    Serial.printf("{\"evt\":\"state\",\"on\":%u,\"color\":%u,\"why\":%u,\"seq\":%u,\"lat\":%u}\n", s->on, s->color, s->why, s->h.seq, (unsigned)lat);
  }
}

void loop() {
  static String line;
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c != '\n') { line += c; continue; }
    line.trim();
    if (line == "pair") { g_pairUntil = millis() + 60000; Serial.println("{\"evt\":\"pair_open\"}"); }
    else if (line.startsWith("set ") && g_has) {
      SetMsg m; m.h.type = M_SET; m.h.seq = ++g_seq; m.on = line.charAt(4) == '1'; m.color = line.substring(6).toInt();
      g_setSeq = m.h.seq; g_setAt = millis();
      esp_err_t e = esp_now_send(g_peer, (uint8_t*)&m, sizeof m);
      Serial.printf("{\"evt\":\"sent\",\"seq\":%u,\"err\":%d}\n", m.h.seq, (int)e);
    } else if (line == "heap") heap("ask");
    line = "";
  }
  handleRx();
  delay(2);
}
