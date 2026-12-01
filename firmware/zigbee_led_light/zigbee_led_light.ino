// Retro - DEN LED ZIGBEE gia lap (de test khi chua mua den Zigbee that)
// Nap vao MOT board ESP32-C6 hoac ESP32-H2 khac. Board nay se thanh "bong den Zigbee":
// Retro H2 (coordinator) ghep voi no va bat/tat LED tren board.
//
// Arduino IDE (arduino-esp32 4.x - da bien dich thu voi 4.0.0):
//   Zigbee mode:      Zigbee ED (end device)
//   Partition Scheme: Zigbee 4MB with spiffs
//
// Cach test:
//   1. Bat H2 Retro truoc (tu mo cua ghep 180 s sau khi khoi dong).
//   2. Cap dien board nay -> no tu tim va vao mang. LED nhay nhanh trong luc tim.
//   3. Go vao Serial Monitor cua H2:  {"cmd":"zb_list"}  roi  {"cmd":"zb_toggle","id":0}
//   4. Giu nut BOOT tren board nay 3 s: xoa mang, ghep lai tu dau.

#ifndef ZIGBEE_MODE_ED
#error "Chon Tools > Zigbee mode > Zigbee ED (end device)"
#endif

#include "Zigbee.h"

constexpr int PIN_LED = 13;         // H2 SuperMini: LED tren board o GPIO 13. Board khac: doi chan, hoac noi LED + tro 330R vao mot GPIO trong (vd 22)
constexpr bool LED_ACTIVE_LOW = false;
constexpr int PIN_BOOT = 9;
constexpr uint8_t LIGHT_EP = 10;

ZigbeeLight zbLight(LIGHT_EP);

void setLed(bool on) {
  digitalWrite(PIN_LED, (on ^ LED_ACTIVE_LOW) ? HIGH : LOW);
  Serial.printf("Den: %s\n", on ? "BAT" : "TAT");
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED, OUTPUT); digitalWrite(PIN_LED, LED_ACTIVE_LOW);
  pinMode(PIN_BOOT, INPUT_PULLUP);

  zbLight.setManufacturerAndModel("Retro", "LED-Demo");
  zbLight.onLightChange(setLed);
  Zigbee.addEndpoint(&zbLight);

  if (!Zigbee.begin()) { Serial.println("Zigbee loi, khoi dong lai"); delay(1000); ESP.restart(); }
  Serial.print("Dang tim mang Retro");
  while (!Zigbee.connected()) {          // nhay nhanh khi dang tim
    digitalWrite(PIN_LED, !digitalRead(PIN_LED)); Serial.print('.'); delay(150);
  }
  Serial.println("\nDa vao mang!");
  setLed(false);
}

void loop() {
  if (digitalRead(PIN_BOOT) == LOW) {
    uint32_t t = millis();
    while (digitalRead(PIN_BOOT) == LOW) {
      delay(50);
      if (millis() - t > 3000) { Serial.println("Xoa mang, ghep lai..."); delay(500); Zigbee.factoryReset(); }
    }
  }
  delay(50);
}
