#ifdef ARDUINO
#include "board.h"
#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <esp_timer.h>
#include "dht11.h"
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
  pinMode(PIN_DHT, INPUT_PULLUP);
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

// Doc DHT11 tu viet: dem thoi gian bang dong ho phan cung (us), tat ngat toi da kDhtBudgetUs moi lan doc.
// Cam bien tra loi hong thi bo lan doc nay (giu ket qua cu toi khi qua 3 lan hong lien tiep moi tra NaN).
static constexpr int64_t kDhtBudgetUs = 6000;
static portMUX_TYPE g_dhtMux = portMUX_INITIALIZER_UNLOCKED;

// Cho chan ve muc `level` (true = cao); tra so us da cho, -1 neu qua han `deadline`.
static inline int32_t dhtWait(bool level, int64_t deadline) {
  const int64_t t0 = esp_timer_get_time();
  while ((digitalRead(PIN_DHT) == HIGH) != level)
    if (esp_timer_get_time() > deadline) return -1;
  return (int32_t)(esp_timer_get_time() - t0);
}

static bool dhtReadRaw(uint8_t out[5]) {
  pinMode(PIN_DHT, OUTPUT);
  digitalWrite(PIN_DHT, LOW);
  delay(20);  // DHT11 can >= 18 ms muc thap de bat dau (ngoai doan tat ngat)
  uint16_t hi[kDhtBits];
  bool ok = true;
  portENTER_CRITICAL(&g_dhtMux);
  pinMode(PIN_DHT, INPUT_PULLUP);
  const int64_t deadline = esp_timer_get_time() + kDhtBudgetUs;
  // tra loi cua cam bien: thap ~80 us, cao ~80 us
  if (dhtWait(false, deadline) < 0 || dhtWait(true, deadline) < 0 || dhtWait(false, deadline) < 0) ok = false;
  for (int i = 0; ok && i < kDhtBits; ++i) {
    if (dhtWait(true, deadline) < 0) { ok = false; break; }   // het muc thap ~50 us
    const int32_t w = dhtWait(false, deadline);               // do dai muc cao = gia tri bit
    if (w < 0) { ok = false; break; }
    hi[i] = (uint16_t)w;
  }
  portEXIT_CRITICAL(&g_dhtMux);
  if (ok) dht11Pack(hi, out);
  return ok;
}

void boardSense(float& t, float& h) {
  static uint32_t lastAt = 0;
  static bool have = false;
  static float lt = NAN, lh = NAN;
  static int bad = 0;
  const uint32_t now = millis();
  if (have && now - lastAt < 2000) { t = lt; h = lh; return; }  // DHT11 doc toi da 1 lan / 2 s
  lastAt = now;
  have = true;
  uint8_t b[5];
  float nt, nh;
  if (dhtReadRaw(b) && dht11Decode(b, nt, nh)) { lt = nt; lh = nh; bad = 0; }
  else if (++bad >= 3) { lt = NAN; lh = NAN; }
  t = lt;
  h = lh;
}

void boardPush(int x1, int y1, int x2, int y2, const uint16_t* px) {
  const uint32_t n = (uint32_t)(x2 - x1 + 1) * (uint32_t)(y2 - y1 + 1);
  tft.startWrite();
  tft.setAddrWindow(x1, y1, x2 - x1 + 1, y2 - y1 + 1);
  tft.writePixels(const_cast<uint16_t*>(px), n, true, true);  // da big-endian: gui thang
  tft.endWrite();
}
#endif
