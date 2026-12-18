// Spike chang 8, phia den (ESP32-C6 Super Mini): Zigbee end device, den mau RGB WS2812 GPIO8.
// In "LIGHT on r g b lv" moi lan coordinator doi den (PC gan gio de do tre). Giu BOOT 3 s: reset Zigbee ve xuong.
#include <Arduino.h>
#ifndef ZIGBEE_MODE_ED
#error "Can ZigbeeMode=ed"
#endif
#include "Zigbee.h"

ZigbeeColorDimmableLight g_light(10);

static void onRgb(bool on, uint8_t r, uint8_t g, uint8_t b, uint8_t lv) {
  float k = lv / 255.0f / 4;  // diu mat
  if (on) rgbLedWrite(8, r * k, g * k, b * k); else rgbLedWrite(8, 0, 0, 0);
  Serial.printf("LIGHT %d %u %u %u %u\n", on, r, g, b, lv);
}

void setup() {
  Serial.begin(115200);
  rgbLedWrite(8, 0, 0, 0);
  pinMode(9, INPUT_PULLUP);
  Zigbee.setPrimaryChannelMask(1UL << 25);
  Zigbee.role(ZIGBEE_END_DEVICE);
  g_light.setLightColorCapabilities(ZIGBEE_COLOR_CAPABILITY_X_Y);
  g_light.onLightChangeRgb(onRgb);
  g_light.setManufacturerAndModel("Retro", "RetroLight");
  Zigbee.addEndpoint(&g_light);
  if (!Zigbee.begin()) { Serial.println("ZB begin loi"); delay(1000); ESP.restart(); }
  uint32_t t = millis();
  while (!Zigbee.connected()) { rgbLedWrite(8, 0, 0, (millis() / 300) & 1 ? 40 : 0); delay(50); }
  rgbLedWrite(8, 0, 0, 0);
  Serial.printf("JOINED sau %u ms\n", (unsigned)(millis() - t));
}

void loop() {
  if (digitalRead(9) == LOW) {
    uint32_t t = millis();
    while (digitalRead(9) == LOW) delay(20);
    if (millis() - t > 3000) { Serial.println("factory reset"); Zigbee.factoryReset(); }
  }
  delay(20);
}
