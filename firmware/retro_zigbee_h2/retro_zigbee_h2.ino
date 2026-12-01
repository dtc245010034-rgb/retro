// Retro - board Zigbee (ESP32-H2 SuperMini)
// Vai tro: Zigbee COORDINATOR + cau UART voi ESP32-C6 chinh.
//   - Lap mang Zigbee, mo cua ghep thiet bi, bat/tat den Zigbee (cluster On/Off).
//   - LED tren board H2 de test: C6 (hoac Serial Monitor) gui lenh "led" la LED doi trang thai.
//   - Giao tiep bang JSON moi dong, giong app PC.
//
// ===== Cai dat Arduino IDE (arduino-esp32 >= 3.0) =====
//   Board:            ESP32H2 Dev Module
//   Zigbee mode:      Zigbee ZCZR (coordinator/router)
//   Partition Scheme: Zigbee ZCZR 4MB with spiffs
//   USB CDC On Boot:  Enabled   (de xem log qua cong USB cua H2)
//   Thu vien:         ArduinoJson (Benoit Blanchon) >= 7
//
// ===== Noi day voi C6 (xem WIRING.md muc 6) =====
//   H2 TX (GPIO 24) -> C6 GPIO 0 (RX)
//   H2 RX (GPIO 23) <- C6 GPIO 1 (TX)
//   3V3, GND chung.  KHONG cam USB vao H2 khi dang lay 3V3 tu breadboard (tru luc nap code: rut day 3V3 truoc).
//
// ===== Lenh nhan (tu C6 qua UART, hoac go thang vao Serial Monitor cua H2) =====
//   {"cmd":"ping"}                         -> {"evt":"pong"}
//   {"cmd":"led"} / {"cmd":"led","on":true} -> doi / dat LED tren board
//   {"cmd":"zb_permit","sec":180}          -> mo cua ghep thiet bi Zigbee
//   {"cmd":"zb_list"}                      -> danh sach thiet bi da ghep
//   {"cmd":"zb","id":0,"on":true}          -> bat/tat thiet bi so id (theo zb_list)
//   {"cmd":"zb_all","on":false}            -> bat/tat tat ca den
//   {"cmd":"zb_toggle","id":0}             -> dao trang thai
// ===== Su kien gui ve =====
//   {"evt":"hello"...}, {"evt":"zb_ready"}, {"evt":"zb_joined","id":..}, {"evt":"zb_list","devs":[...]}, {"evt":"ok"/"error"}

#ifndef ZIGBEE_MODE_ZCZR
#error "Chon Tools > Zigbee mode > Zigbee ZCZR (coordinator/router)"
#endif

#include <Arduino.h>
#include <ArduinoJson.h>
#include "Zigbee.h"

// ---- Chan ----
constexpr int PIN_LED = 13;        // LED tren H2 SuperMini (doi neu board ban khac: DevKit dung RGB GPIO 8)
constexpr bool LED_ACTIVE_LOW = false;
constexpr int PIN_UART_RX = 23, PIN_UART_TX = 24;
constexpr int PIN_BOOT = 9;        // nut BOOT: giu 3 s = mo cua ghep 180 s
constexpr uint8_t SWITCH_EP = 5;
constexpr uint8_t ZB_CHANNEL = 25; // xa cac kenh Wi-Fi 1/6/11

HardwareSerial Link(1);            // UART1 noi voi C6
ZigbeeSwitch zbSwitch(SWITCH_EP);  // "cong tac" o phia coordinator, dieu khien den da bind

bool ledOn = false;
uint32_t blinkUntil = 0;           // nhay LED khi dang mo cua ghep
size_t knownCount = 0;

void setLed(bool on) { ledOn = on; digitalWrite(PIN_LED, (on ^ LED_ACTIVE_LOW) ? HIGH : LOW); }

// Gui 1 dong JSON ra ca UART (toi C6) va USB (de debug)
void emit(JsonDocument &d) {
  serializeJson(d, Link); Link.println();
  serializeJson(d, Serial); Serial.println();
}
void emitSimple(const char *evt, const char *msg = nullptr) {
  JsonDocument d; d["evt"] = evt; if (msg) d["msg"] = msg; emit(d);
}

// Lay thiet bi thu id trong danh sach da bind
zb_device_params_t *deviceAt(int id) {
  int i = 0;
  for (auto *dev : zbSwitch.getBoundDevices()) { if (i++ == id) return dev; }
  return nullptr;
}

void sendList() {
  JsonDocument d; d["evt"] = "zb_list";
  JsonArray arr = d["devs"].to<JsonArray>();
  int i = 0;
  for (auto *dev : zbSwitch.getBoundDevices()) {
    JsonObject o = arr.add<JsonObject>();
    char ieee[24];
    snprintf(ieee, sizeof ieee, "%02X%02X%02X%02X%02X%02X%02X%02X",
             dev->ieee_addr[7], dev->ieee_addr[6], dev->ieee_addr[5], dev->ieee_addr[4],
             dev->ieee_addr[3], dev->ieee_addr[2], dev->ieee_addr[1], dev->ieee_addr[0]);
    o["id"] = i++; o["addr"] = dev->short_addr; o["ep"] = dev->endpoint; o["ieee"] = ieee;
  }
  emit(d);
}

void handle(const String &line) {
  JsonDocument d;
  if (deserializeJson(d, line)) { emitSimple("error", "bad json"); return; }
  const char *cmd = d["cmd"] | "";

  if (!strcmp(cmd, "ping")) { emitSimple("pong"); return; }
  if (!strcmp(cmd, "led")) {
    setLed(d["on"].is<bool>() ? d["on"].as<bool>() : !ledOn);
    JsonDocument r; r["evt"] = "led"; r["on"] = ledOn; emit(r); return;
  }
  if (!Zigbee.started()) { emitSimple("error", "zigbee chua san sang"); return; }

  if (!strcmp(cmd, "zb_permit")) {
    uint8_t sec = constrain((int)(d["sec"] | 180), 1, 254);
    Zigbee.openNetwork(sec); blinkUntil = millis() + sec * 1000UL;
    JsonDocument r; r["evt"] = "zb_permit"; r["sec"] = sec; emit(r);
  } else if (!strcmp(cmd, "zb_list")) {
    sendList();
  } else if (!strcmp(cmd, "zb_all")) {
    if (d["on"] | true) zbSwitch.lightOn(); else zbSwitch.lightOff();
    emitSimple("ok", "zb_all");
  } else if (!strcmp(cmd, "zb") || !strcmp(cmd, "zb_toggle")) {
    auto *dev = deviceAt(d["id"] | -1);
    if (!dev) { emitSimple("error", "khong co thiet bi id nay"); return; }
    if (!strcmp(cmd, "zb_toggle")) zbSwitch.lightToggle(dev->endpoint, dev->short_addr);
    else if (d["on"] | false) zbSwitch.lightOn(dev->endpoint, dev->short_addr);
    else zbSwitch.lightOff(dev->endpoint, dev->short_addr);
    JsonDocument r; r["evt"] = "zb"; r["id"] = d["id"]; r["sent"] = cmd; emit(r);
  } else {
    emitSimple("error", "unknown cmd");
  }
}

void readLine(Stream &s, String &buf) {
  while (s.available()) {
    char c = s.read();
    if (c == '\n') { buf.trim(); if (buf.length()) handle(buf); buf = ""; }
    else if (buf.length() < 256) buf += c;
  }
}

void setup() {
  Serial.begin(115200);
  Link.begin(115200, SERIAL_8N1, PIN_UART_RX, PIN_UART_TX);
  pinMode(PIN_LED, OUTPUT); setLed(false);
  pinMode(PIN_BOOT, INPUT_PULLUP);

  // arduino-esp32 4.x: dat vai tro truoc khi them endpoint (3.x thi bo dong nay va dung Zigbee.begin(ZIGBEE_COORDINATOR))
  if (!Zigbee.role(ZIGBEE_COORDINATOR)) { Serial.println("Zigbee init loi"); delay(1000); ESP.restart(); }
  zbSwitch.setManufacturerAndModel("Retro", "RetroHub-H2");
  zbSwitch.allowMultipleBinding(true);       // cho phep dieu khien nhieu den
  Zigbee.addEndpoint(&zbSwitch);
  Zigbee.setPrimaryChannelMask(1UL << ZB_CHANNEL);
  Zigbee.setRebootOpenNetwork(180);          // moi lan khoi dong: mo cua ghep 180 s

  JsonDocument h; h["evt"] = "hello"; h["device"] = "retro-zigbee-h2"; h["fw"] = "0.1"; emit(h);
  if (!Zigbee.begin()) {
    emitSimple("error", "Zigbee.begin that bai, khoi dong lai");
    delay(1000); ESP.restart();
  }
  emitSimple("zb_ready");
  blinkUntil = millis() + 180000UL;
}

void loop() {
  static String bufLink, bufUsb;
  readLine(Link, bufLink);
  readLine(Serial, bufUsb);   // go lenh thang tu Serial Monitor de test khong can C6

  // Bao khi co thiet bi moi bind vao
  size_t n = zbSwitch.getBoundDevices().size();
  if (n != knownCount) {
    if (n > knownCount) { JsonDocument r; r["evt"] = "zb_joined"; r["id"] = (int)n - 1; emit(r); }
    knownCount = n; sendList();
  }

  // Nut BOOT giu 3 s: mo cua ghep
  static uint32_t pressedAt = 0;
  if (digitalRead(PIN_BOOT) == LOW) {
    if (!pressedAt) pressedAt = millis();
    else if (millis() - pressedAt > 3000) { Zigbee.openNetwork(180); blinkUntil = millis() + 180000UL; pressedAt = UINT32_MAX - 1; emitSimple("zb_permit"); }
  } else pressedAt = 0;

  // LED nhay cham khi dang cho ghep (neu khong ai dang dieu khien LED)
  static uint32_t lastBlink = 0;
  if (blinkUntil && millis() < blinkUntil && millis() - lastBlink > 500) { lastBlink = millis(); setLed(!ledOn); }
  else if (blinkUntil && millis() >= blinkUntil) { blinkUntil = 0; setLed(false); }

  delay(5);
}
