// Spike chang 8, phia dock: Zigbee coordinator (lap mang, mo ghep 180 s), dieu khien den mau qua ZCL.
// Kem ESP-NOW (Wi-Fi STA kenh co dinh) phat broadcast moi "load" ms de do tranh song.
// Lenh Serial (921600): "on" "off" "c <r> <g> <b>" "open" (mo ghep 180 s) "load <ms>" (0 = tat) "heap".
// Thu tu khoi dong theo context.md: Zigbee truoc, roi Wi-Fi; goi esp_coex_wifi_i154_enable().
#include <Arduino.h>
#ifndef ZIGBEE_MODE_ZCZR
#error "Can ZigbeeMode=zczr"
#endif
#include "Zigbee.h"
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_coexist.h>

ZigbeeColorDimmerSwitch g_sw(5);
static const uint8_t BCAST[6] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
static uint32_t g_load = 0, g_sent = 0, g_lastLoad = 0;

static bool g_wifi = false;
static void wifiOn() {
  if (g_wifi) return;
  WiFi.mode(WIFI_STA);
  esp_coex_wifi_i154_enable();
  esp_wifi_set_channel(6, WIFI_SECOND_CHAN_NONE);
  esp_now_init();
  esp_now_peer_info_t b = {}; memcpy(b.peer_addr, BCAST, 6); b.channel = 6; b.ifidx = WIFI_IF_STA; esp_now_add_peer(&b);
  g_wifi = true;
}
static void heap(const char* t) {
  Serial.printf("{\"evt\":\"heap\",\"tag\":\"%s\",\"free\":%u,\"min\":%u,\"block\":%u}\n", t, (unsigned)esp_get_free_heap_size(),
                (unsigned)esp_get_minimum_free_heap_size(), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
}

void setup() {
  Serial.begin(921600);
  delay(300);
  heap("boot");
#if ESP_ARDUINO_VERSION_MAJOR >= 4
  Zigbee.role(ZIGBEE_COORDINATOR);
#endif
  g_sw.setManufacturerAndModel("Retro", "RetroDock");
  g_sw.allowMultipleBinding(true);
  Zigbee.addEndpoint(&g_sw);
  Zigbee.setRebootOpenNetwork(180);
  uint32_t t = millis();
#if ESP_ARDUINO_VERSION_MAJOR >= 4
  if (!Zigbee.begin())
#else
  if (!Zigbee.begin(ZIGBEE_COORDINATOR))
#endif
 { Serial.println("{\"evt\":\"err\",\"msg\":\"zb begin\"}"); delay(1000); ESP.restart(); }
  Serial.printf("{\"evt\":\"zb_up\",\"ms\":%u}\n", (unsigned)(millis() - t));
  heap("after_zb");

  Serial.println("{\"evt\":\"hello\",\"device\":\"spike_zigbee_dock\"}");
}

void loop() {
  static String line;
  static bool wasBound = false;
  if (g_sw.bound() && !wasBound) { wasBound = true; Serial.println("{\"evt\":\"bound\"}"); heap("bound"); }
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c != '\n') { line += c; continue; }
    line.trim();
    if (line == "on") { g_sw.lightOn(); Serial.println("{\"evt\":\"cmd\",\"c\":\"on\"}"); }
    else if (line == "off") { g_sw.lightOff(); Serial.println("{\"evt\":\"cmd\",\"c\":\"off\"}"); }
    else if (line.startsWith("c ")) {
      int r = 0, g = 0, b = 0; sscanf(line.c_str() + 2, "%d %d %d", &r, &g, &b);
      g_sw.setLightColor(r, g, b);
      Serial.printf("{\"evt\":\"cmd\",\"c\":\"color\",\"rgb\":[%d,%d,%d]}\n", r, g, b);
    } else if (line == "open") { Zigbee.openNetwork(180); Serial.println("{\"evt\":\"open\"}"); }
    else if (line.startsWith("load ")) { g_load = line.substring(5).toInt(); g_sent = 0; Serial.printf("{\"evt\":\"load\",\"ms\":%u}\n", (unsigned)g_load); }
    else if (line == "zbreset") { Serial.println("{\"evt\":\"zbreset\"}"); delay(50); Zigbee.factoryReset(); }
    else if (line == "wifi") { wifiOn(); heap("after_wifi_espnow"); }
    else if (line == "heap") { heap("ask"); Serial.printf("{\"evt\":\"espnow_sent\",\"n\":%u}\n", (unsigned)g_sent); }
    line = "";
  }
  if (g_load && g_wifi && millis() - g_lastLoad >= g_load) {
    g_lastLoad = millis();
    uint8_t pkt[200]; memset(pkt, 0xA5, sizeof pkt);
    if (esp_now_send(BCAST, pkt, sizeof pkt) == ESP_OK) ++g_sent;
  }
  delay(2);
}
