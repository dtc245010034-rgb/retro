// Thu goi gia (chang 7, task 29): chay tren chinh Super Mini da ghep (cung MAC voi "Den 1"), gui STATE KHONG ma hoa
// toi dock: on=1, mau 5 (xanh duong), why=1 (nut). Dock dung thi phai bo qua: status.devs khong doi theo.
// Serial: "mac xx:xx:xx:xx:xx:xx ch" de dat MAC dock + kenh, roi gui moi 2 s.
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

static uint8_t g_dock[6]; static bool g_set = false; static uint8_t g_ch = 11;

void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_STA);
  esp_now_init();
  Serial.println("spoof: cho lenh 'mac aa:bb:cc:dd:ee:ff kenh'");
}

void loop() {
  if (Serial.available()) {
    String l = Serial.readStringUntil('\n'); l.trim();
    unsigned m[6], ch;
    if (sscanf(l.c_str(), "mac %x:%x:%x:%x:%x:%x %u", &m[0], &m[1], &m[2], &m[3], &m[4], &m[5], &ch) == 7) {
      for (int i = 0; i < 6; ++i) g_dock[i] = (uint8_t)m[i];
      g_ch = (uint8_t)ch;
      esp_wifi_set_channel(g_ch, WIFI_SECOND_CHAN_NONE);
      esp_now_peer_info_t p = {}; memcpy(p.peer_addr, g_dock, 6); p.channel = g_ch; p.ifidx = WIFI_IF_STA; p.encrypt = false;
      esp_now_add_peer(&p);
      g_set = true;
      Serial.printf("spoof: gui toi dock kenh %u\n", g_ch);
    }
  }
  static uint32_t last = 0; static uint16_t seq = 1000;
  if (g_set && millis() - last > 2000) {
    last = millis();
    // Hdr{ver=1,type=4 STATE,seq} + on, color, why (cung bo cuc espnmsg.h)
    uint8_t b[7] = {1, 4, (uint8_t)(seq & 0xff), (uint8_t)(seq >> 8), 0, 1, 1};  // tat, mau do
    ++seq;
    esp_err_t e = esp_now_send(g_dock, b, sizeof b);
    Serial.printf("spoof: gui STATE gia, err=%d\n", (int)e);
  }
  delay(10);
}
