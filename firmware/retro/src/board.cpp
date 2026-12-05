#ifdef ARDUINO
#include "board.h"
#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <DHT.h>
#include <cmath>
#include "keys.h"

// Chan khop WIRING.md va context.md. SD khong dung, GPIO 5 de trong.
static constexpr int PIN_SCK = 21, PIN_MOSI = 19, PIN_MISO = 20;
static constexpr int PIN_TFT_CS = 18, PIN_TFT_DC = 6, PIN_TFT_RST = 7, PIN_BL = 22;
static constexpr int PIN_UP = 2, PIN_OK = 3, PIN_DOWN = 11;  // xep doc tren vo: tren / OK / duoi
static constexpr int PIN_BUZZER = 4, PIN_DHT = 10;
static constexpr uint32_t BL_FREQ = 5000;
static constexpr uint8_t BL_BITS = 8;

static Adafruit_ST7735 tft(PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST);
static DHT dht(PIN_DHT, DHT11);
static KeyDecoder keys;

void boardInit() {
  pinMode(PIN_UP, INPUT_PULLUP);
  pinMode(PIN_OK, INPUT_PULLUP);
  pinMode(PIN_DOWN, INPUT_PULLUP);
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);  // coi luc nghi o LOW
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI);
  tft.initR(INITR_BLACKTAB);      // lech mau/le thi thu INITR_GREENTAB
  tft.setRotation(3);             // ngang 160x128, man lap nguoc trong vo
  tft.fillScreen(ST77XX_BLACK);
  ledcAttach(PIN_BL, BL_FREQ, BL_BITS);
  dht.begin();
}

bool boardKey(Key& out, uint32_t now) {
  uint8_t raw = 0;
  if (digitalRead(PIN_UP) == LOW) raw |= kBtnUp;
  if (digitalRead(PIN_OK) == LOW) raw |= kBtnOk;
  if (digitalRead(PIN_DOWN) == LOW) raw |= kBtnDown;
  return keys.update(raw, now, out);
}

void boardBacklight(uint8_t v) { ledcWrite(PIN_BL, v < 5 ? 5 : v); }

void boardBeep(uint16_t ms) {
  if (ms) tone(PIN_BUZZER, 2700, ms);  // coi thu dong: 2,7 kHz keu to nhat
}

void boardSense(float& t, float& h) {
  // Thu vien DHT tu giu ket qua 2 s; doc loi tra NaN.
  t = dht.readTemperature();
  h = dht.readHumidity();
  if (std::isnan(t) || std::isnan(h)) { t = NAN; h = NAN; }
}

void boardPush(int x1, int y1, int x2, int y2, const uint16_t* px) {
  const uint32_t n = (uint32_t)(x2 - x1 + 1) * (uint32_t)(y2 - y1 + 1);
  tft.startWrite();
  tft.setAddrWindow(x1, y1, x2 - x1 + 1, y2 - y1 + 1);
  tft.writePixels(const_cast<uint16_t*>(px), n, true, true);  // da big-endian: gui thang
  tft.endWrite();
}
#endif
