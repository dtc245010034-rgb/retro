// Retro - giai doan 1: man hinh + 3 nut + buzzer + DHT11 + giao tiep PC qua USB (JSON moi dong)
#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <DHT.h>
#include <ArduinoJson.h>

// ---- Chan ----
// SPI mac dinh cua ESP32-C6: SCK 21, MOSI 19, MISO 20, CS 18. LED man hinh: GPIO 22 noi thang (PWM).
constexpr int PIN_SCK = 21, PIN_MOSI = 19, PIN_MISO = 20, PIN_TFT_CS = 18, PIN_TFT_DC = 6, PIN_TFT_RST = 7, PIN_SD_CS = 5;
constexpr int PIN_BTN[3] = {2, 3, 11};   // trai / OK / phai, noi xuong GND
constexpr int PIN_BUZZER = 4;            // qua transistor S8050
constexpr int PIN_DHT = 10;   
constexpr int PIN_BL = 22;    // den nen man hinh, PWM

Adafruit_ST7735 tft(PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST);
DHT dht(PIN_DHT, DHT11);

enum Page { PAGE_HOME, PAGE_NOTIFY, PAGE_INFO, PAGE_COUNT };
int page = PAGE_HOME;
bool dirty = true;
float tempC = NAN, hum = NAN;
String notifTitle = "Chua co", notifBody = "thong bao nao";
bool notifUnread = false;
uint8_t brightness = 200;

// Buzzer THU DONG: phai phat song vuong (tone), 2.7 kHz la tan so keu to nhat
void beep(uint16_t ms) { if (ms) tone(PIN_BUZZER, 2700, ms); }
void setBacklight(int v) { brightness = constrain(v, 5, 255); ledcWrite(PIN_BL, brightness); }

void sendStatus() {
  JsonDocument d;
  d["type"] = "status"; d["page"] = page; d["temp"] = tempC; d["hum"] = hum;
  d["brightness"] = brightness; d["uptime"] = millis() / 1000;
  serializeJson(d, Serial); Serial.println();
}

void drawHeader(const char *title) {
  tft.fillScreen(ST77XX_BLACK);
  tft.fillRect(0, 0, 160, 16, 0x1A9F);
  tft.setTextColor(ST77XX_WHITE); tft.setTextSize(1); tft.setCursor(4, 4); tft.print(title);
  if (notifUnread) tft.fillCircle(152, 8, 4, ST77XX_RED);
}

void draw() {
  dirty = false;
  switch (page) {
    case PAGE_HOME: {
      drawHeader("RETRO");
      uint32_t s = millis() / 1000;
      tft.setTextSize(3); tft.setTextColor(ST77XX_YELLOW); tft.setCursor(8, 28);
      if (isnan(tempC)) tft.print("--.-"); else tft.print(tempC, 1);
      tft.setTextSize(1); tft.print(" C");
      tft.setTextSize(2); tft.setTextColor(ST77XX_CYAN); tft.setCursor(8, 64);
      if (isnan(hum)) tft.print("-- %"); else { tft.print((int)hum); tft.print(" %"); }
      tft.setTextSize(1); tft.setTextColor(0x8410); tft.setCursor(8, 108);
      tft.printf("Uptime %02lu:%02lu:%02lu", s / 3600, (s / 60) % 60, s % 60);
      break;
    }
    case PAGE_NOTIFY:
      notifUnread = false;
      drawHeader("THONG BAO");
      tft.setTextColor(ST77XX_YELLOW); tft.setTextSize(2); tft.setCursor(4, 24); tft.print(notifTitle);
      tft.setTextColor(ST77XX_WHITE); tft.setTextSize(1); tft.setCursor(4, 48); tft.print(notifBody);
      break;
    case PAGE_INFO:
      drawHeader("THONG TIN");
      tft.setTextSize(1); tft.setTextColor(ST77XX_WHITE); tft.setCursor(4, 24);
      tft.printf("Chip: %s\nFlash: %lu MB\nRAM trong: %lu KB\nDo sang: %u\n\nOK: doi do sang",
                 ESP.getChipModel(), ESP.getFlashChipSize() >> 20, ESP.getFreeHeap() >> 10, brightness);
      break;
  }
}

void handleCommand(const String &line) {
  JsonDocument d;
  if (deserializeJson(d, line)) { Serial.println("{\"type\":\"error\",\"msg\":\"bad json\"}"); return; }
  const char *cmd = d["cmd"] | "";
  if (!strcmp(cmd, "notify")) {
    notifTitle = d["title"] | "Thong bao"; notifBody = d["body"] | "";
    notifUnread = true; page = PAGE_NOTIFY; beep(d["beep"] | 150); dirty = true;
  } else if (!strcmp(cmd, "page")) { page = constrain((int)(d["value"] | 0), 0, PAGE_COUNT - 1); dirty = true; }
  else if (!strcmp(cmd, "brightness") || !strcmp(cmd, "bright")) { setBacklight(d["value"] | 200); dirty = true; }
  else if (!strcmp(cmd, "beep")) beep(d["ms"] | 100);
  else if (!strcmp(cmd, "status")) { /* chi tra ve status */ }
  else { Serial.println("{\"type\":\"error\",\"msg\":\"unknown cmd\"}"); return; }
  sendStatus();
}

void setup() {
  Serial.begin(115200);
  for (int p : PIN_BTN) pinMode(p, INPUT_PULLUP);
  pinMode(PIN_BUZZER, OUTPUT); digitalWrite(PIN_BUZZER, LOW);
  pinMode(PIN_SD_CS, OUTPUT); digitalWrite(PIN_SD_CS, HIGH); // nha bus cho the SD
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI);
  tft.initR(INITR_BLACKTAB);   // neu mau/le bi lech thi thu INITR_GREENTAB
  tft.setRotation(3);          // ngang 160x128, xoay 180 do (man lap nguoc trong vo)
  if (!ledcAttach(PIN_BL, 5000, 8)) Serial.println("{\"type\":\"error\",\"msg\":\"backlight pwm\"}");
  setBacklight(brightness);
  dht.begin();
  beep(80);
  Serial.println("{\"type\":\"hello\",\"device\":\"retro\",\"fw\":\"0.3\"}");
}

void loop() {
  static String rx;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') { rx.trim(); if (rx.length()) handleCommand(rx); rx = ""; }
    else if (rx.length() < 512) rx += c;
  }

  // Nut bam: chong doi 30 ms, bat suon nhan
  static bool last[3] = {true, true, true};
  static uint32_t lastT[3] = {0};
  for (int i = 0; i < 3; i++) {
    bool v = digitalRead(PIN_BTN[i]);
    if (v != last[i] && millis() - lastT[i] > 30) {
      lastT[i] = millis(); last[i] = v;
      if (!v) {
        beep(20);
        if (i == 0) page = (page + PAGE_COUNT - 1) % PAGE_COUNT;
        else if (i == 2) page = (page + 1) % PAGE_COUNT;
        else if (page == PAGE_INFO) setBacklight(brightness >= 250 ? 50 : brightness + 50);
        dirty = true;
        Serial.printf("{\"type\":\"button\",\"id\":%d}\n", i);
      }
    }
  }

  static uint32_t lastSense = 0;
  if (millis() - lastSense > 2000) {
    lastSense = millis();
    tempC = dht.readTemperature(); hum = dht.readHumidity();
    if (page == PAGE_HOME) dirty = true;
  }

  if (dirty) draw();
}
