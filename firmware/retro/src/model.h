// Trang thai va dieu huong cua dock: thuan tuy, khong phu thuoc phan cung, khong exception.
#pragma once
#include <cmath>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>
#include "clock.h"
#include "wifimgr.h"

enum class Page { Home, Weather, Notify, Devices, Settings };
enum class Key { Up, Ok, Down, Back };  // Back = giu OK 600 ms

struct Notification { std::string app, sender, body; uint32_t at = 0; bool read = false; };
struct Settings {
  uint8_t brightness = 200, theme = 0, clock = 0;
  uint16_t idleSec = 60;
  bool sound = true;
  bool wifi = true;  // bat Wi-Fi
  float tempOffset = 0;
  float lat = 21.03f, lon = 105.85f;  // khu vuc thoi tiet (mac dinh Ha Noi)
  std::string city = "Hà Nội";        // ten hien tren trang Thoi tiet, toi da 24 byte
};

// Du lieu do he thong khac cap (Wi-Fi, dong ho, thoi tiet, Zigbee): Model chi giu de UI ve, khong co logic.
enum class WxIcon : uint8_t { Sun, Part, Cloud, Rain };
enum class DevIcon : uint8_t { Bulb, Fan, Plug };
struct WxDay { std::string dow; WxIcon icon = WxIcon::Sun; int lo = 0, hi = 0; };
struct Weather {
  bool valid = false;             // chua lay duoc lan nao thi false
  std::string city, desc, updated;  // updated: gio cap nhat cuoi ("09:30"), hien khi mat mang
  WxIcon icon = WxIcon::Sun;
  int temp = 0, rain = 0, wind = 0;  // do C, % mua, km/h
  WxDay days[3];
};
struct Device { std::string name; bool on = false, ok = true, pending = false; DevIcon icon = DevIcon::Plug; };
struct Env {
  int minutes = -1;      // gio trong ngay, phut ke tu 0:00; -1 = chua co gio
  std::string date;      // vd. "T5 3/12", hien o man cho
  bool wifi = false;     // dang noi mang
  int bars = 0;          // vach song 0..3 (barsFromRssi)
  std::string ssid, ip;  // mang dang noi (da qua cleanText), dia chi IP
  int rssi = 0;          // dBm, 0 = chua co
  WifiState wst = WifiState::NoSaved;
  WifiErr werr = WifiErr::None;
  Weather wx;
  std::vector<Device> devs;
};

struct Model {
  Page page = Page::Home;
  bool inside = false;
  int sel = 0;
  bool idle = false;
  float temp = NAN, hum = NAN;
  std::deque<Notification> notes;
  Settings cfg;
  uint32_t lastInput = 0;
  int itemCount = 0;  // UI dat: so muc cua danh sach trang hien tai
  bool detail = false;  // Notify: dang xem noi dung day du cua thong bao sel
  int scroll = 0;       // dong da cuon trong chi tiet (moi lan bam cuon 2 dong)
  int scrollMax = 0;    // UI dat: so dong cuon duoc toi da cua chi tiet hien tai
  Env env;
  TimeSource timeSrc;    // nguon gio (NTP hoac PC); tick() day Env.minutes/date moi giay
  uint32_t clockAt = 0;  // millis() den luot cap nhat gio ke tiep
  bool clockShown = false;

  void press(Key k, uint32_t now);
  void addNote(Notification n, uint32_t now);  // toi da 20, moi nhat truoc
  void tick(uint32_t now);                     // vao cho
  int unread() const;
};
