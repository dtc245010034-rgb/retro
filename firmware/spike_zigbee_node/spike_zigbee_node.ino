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
  rgbLedWrite(8, 60, 60, 60); delay(1000);  // chop trang 1 s: kiem LED
  rgbLedWrite(8, 0, 0, 0);
  pinMode(9, INPUT_PULLUP);
#if ESP_ARDUINO_VERSION_MAJOR >= 4
  Zigbee.role(ZIGBEE_END_DEVICE);  // core 4.0: phai goi truoc khi cau hinh endpoint
#endif
  g_light.setLightColorCapabilities(ZIGBEE_COLOR_CAPABILITY_X_Y);
  g_light.onLightChangeRgb(onRgb);
  g_light.setManufacturerAndModel("Retro", "RetroLight");
  Zigbee.addEndpoint(&g_light);
#if ESP_ARDUINO_VERSION_MAJOR >= 4
  if (!Zigbee.begin())
#else
  if (!Zigbee.begin(ZIGBEE_END_DEVICE))
#endif
 { Serial.println("ZB begin loi"); }
  uint32_t t = millis();
  while (!Zigbee.connected()) {
    if (Serial.available() && Serial.read() == 'r') { Serial.println("factory reset (serial)"); Zigbee.factoryReset(); }
    rgbLedWrite(8, 0, 0, (millis() / 300) & 1 ? 40 : 0); delay(50);
  }
  rgbLedWrite(8, 0, 0, 0);
  Serial.printf("JOINED sau %u ms\n", (unsigned)(millis() - t));
}

void loop() {
  if (Serial.available() && Serial.read() == 'r') { Serial.println("factory reset (serial)"); Zigbee.factoryReset(); }
  if (digitalRead(9) == LOW) {
    uint32_t t = millis();
    while (digitalRead(9) == LOW) delay(20);
    if (millis() - t > 3000) { Serial.println("factory reset"); Zigbee.factoryReset(); }
  }
  delay(20);
}
