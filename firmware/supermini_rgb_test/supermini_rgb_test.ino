// Thu LED tren ESP32-C6 Super Mini: cau vong muot tren WS2812 GPIO8, nhap nhay LED thuong GPIO15.
void setup() {
  Serial.begin(115200);
  pinMode(15, OUTPUT);
}
void loop() {
  static uint16_t h = 0;
  uint8_t r, g, b, x = (h % 256), s = h / 256;  // 6 doan, moi doan 256 buoc
  switch (s) {
    case 0: r = 255; g = x; b = 0; break;
    case 1: r = 255 - x; g = 255; b = 0; break;
    case 2: r = 0; g = 255; b = x; break;
    case 3: r = 0; g = 255 - x; b = 255; break;
    case 4: r = x; g = 0; b = 255; break;
    default: r = 255; g = 0; b = 255 - x; break;
  }
  rgbLedWrite(8, r / 8, g / 8, b / 8);  // do sang 1/8 cho do choi
  digitalWrite(15, (millis() / 500) & 1);
  if (h % 256 == 0) Serial.printf("hue %u rgb %u,%u,%u\n", h, r, g, b);
  h = (h + 1) % 1536;
  delay(4);  // ca vong ~6 s
}
