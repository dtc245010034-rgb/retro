// Trang thai va dieu huong cua dock: thuan tuy, khong phu thuoc phan cung, khong exception.
#pragma once
#include <cmath>
#include <cstdint>
#include <deque>
#include <string>

enum class Page { Home, Weather, Notify, Devices, Settings };
enum class Key { Up, Ok, Down, Back };  // Back = giu OK 600 ms

struct Notification { std::string app, sender, body; uint32_t at = 0; bool read = false; };
struct Settings {
  uint8_t brightness = 200, theme = 0, clock = 0;
  uint16_t idleSec = 60;
  bool sound = true;
  float tempOffset = 0;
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

  void press(Key k, uint32_t now);
  void addNote(Notification n, uint32_t now);  // toi da 20, moi nhat truoc
  void tick(uint32_t now);                     // vao cho
  int unread() const;
};
