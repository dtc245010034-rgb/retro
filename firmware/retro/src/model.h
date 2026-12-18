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
  uint8_t idleClock = 0;  // gio tren man cho: 0 duoi phai, 1 giua, 2 an, 3 duoi trai, 4 tren trai, 5 tren phai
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
  std::string city, desc, updated;  // updated: gio cap nhat cuoi ("09:30"), hien khi du lieu cu
  uint32_t fetchedAt = 0;           // epoch (giay) luc lay duoc; 0 = khong biet gio
  WxIcon icon = WxIcon::Sun;
  int temp = 0, rain = 0, wind = 0;  // do C, % mua, km/h
  WxDay days[3];
};
// src: nguon thiet bi (0 = ESP-NOW; chang 8 them Zigbee). idx: chi so trong so cua nguon do. color: 0..6 (chi ESP-NOW).
struct Device {
  std::string name;
  bool on = false, ok = true, pending = false;
  DevIcon icon = DevIcon::Plug;
  uint8_t color = 0, src = 0;
  int idx = 0;
};
// BLE (Cai dat > Anh tu dien thoai): ble.cpp nap moi vong. passkey chi de ve len man dock, khong bao gio ra Serial/status.
enum class BleState : uint8_t { Off, NoMem, Waiting, Pairing, Connected, Receiving };
struct BleInfo {
  BleState state = BleState::Off;
  uint32_t passkey = 0;
  bool connected = false;  // co ket noi BLE (ke ca chua ghep xong): khong vao man cho
  int pct = -1;  // tien do nhan anh 0..100, -1 khi khong nhan
};
struct Env {
  int minutes = -1;      // gio trong ngay, phut ke tu 0:00; -1 = chua co gio
  uint32_t epoch = 0;    // epoch UTC (giay) luc Model::tick cap nhat gio; 0 = chua co gio
  std::string date;      // vd. "T5 3/12", hien o man cho
  bool wifi = false;     // dang noi mang
  int bars = 0;          // vach song 0..3 (barsFromRssi)
  std::string ssid, ip;  // mang dang noi (da qua cleanText), dia chi IP
  int rssi = 0;          // dBm, 0 = chua co
  int chan = 0;          // kenh Wi-Fi cua router khi dang noi (net.cpp nap), 0 = khong noi; ESP-NOW theo kenh nay
  WifiState wst = WifiState::NoSaved;
  WifiErr werr = WifiErr::None;
  int wreason = 0;                // ma ly do ngat gan nhat (WifiMgr::lastReason)
  std::vector<std::string> nets;  // SSID cac mang da luu, dung thu tu WifiMgr::nets() (app.cpp nap); khong co mat khau
  Weather wx;
  std::vector<Device> devs;
  BleInfo ble;
};

// Trang Thoi tiet hien "Cap nhat HH:MM" (thay cho "Gio ...") khi co du lieu va: mat Wi-Fi, hoac du lieu cu hon 30 phut
// (can biet ca gio hien tai lan gio luc lay). Khong co gio luc lay (updated rong) thi khong hien.
constexpr uint32_t kWxStaleSec = 30u * 60u;
inline bool wxAged(const Env& e) {
  return e.wx.fetchedAt != 0 && e.epoch != 0 && e.epoch > e.wx.fetchedAt && e.epoch - e.wx.fetchedAt > kWxStaleSec;
}
inline bool wxStale(const Env& e) {
  return e.wx.valid && !e.wx.updated.empty() && (!e.wifi || wxAged(e));
}

// Viec UI nho app.cpp lam (Model khong cham radio/NVS): app doc act sau moi lan bam phim roi dat ve None.
struct UiAct {
  enum Kind : uint8_t { None, SetWifi, Connect, Forget, BleOn, BleOff,
                        DevToggle, DevColor, DevForget, DevPairOpen, DevPairAccept, DevPairReject } kind = None;
  // DevToggle/DevColor/DevForget: dev = Device::idx, src = Device::src; DevToggle: arg = trang thai bat moi (0/1);
  // DevColor: arg = mau ke tiep (0..6).
  int dev = -1, arg = 0;
  uint8_t src = 0;
  std::string ssid;  // Connect/Forget: SSID (nhu trong Env::nets); app tim lai trong danh sach hien tai, khong con thi bo qua
};

struct Model {
  Page page = Page::Home;
  bool inside = false;
  int sel = 0;
  bool idle = false;
  // Anh o man cho (app.cpp nap tu IdlePlayer): idlePx = bo dem 160x128 RGB565 (nullptr = dung dong ho la roi),
  // idleSeq tang moi khi bo dem co khung moi, idleImg = file dang phat hoac -1.
  const uint16_t* idlePx = nullptr;
  uint32_t idleSeq = 0;
  int idleImg = -1;
  float temp = NAN, hum = NAN;
  std::deque<Notification> notes;
  Settings cfg;
  uint32_t lastInput = 0;
  int itemCount = 0;  // UI dat: so muc cua danh sach trang hien tai
  bool detail = false;  // Notify: dang xem noi dung day du cua thong bao sel
  int scroll = 0;       // dong da cuon trong chi tiet (moi lan bam cuon 2 dong)
  int scrollMax = 0;    // UI dat: so dong cuon duoc toi da cua chi tiet hien tai
  // Cai dat > Wi-Fi: sub = 1 la trang con; sub = 2 la trang Anh tu dien thoai (BLE). Muc: 0 = Bat/tat, 1..N = mang da luu (N = env.nets.size()).
  // Thiet bi: sub = 3 la chi tiet thiet bi devSel (vi tri trong env.devs); muc 0 = Bat/Tat, 1 = Doi mau, 2 = Quen.
  // confirm o chi tiet thiet bi = the "Quen?" (confirmSel 0 = Huy, 1 = Quen, mac dinh Huy).
  int sub = 0;
  int devSel = 0;
  // Ghep thiet bi (app.cpp nap tu PairWin moi vong): pairOpen = cua so dang mo, pairLeft = giay con lai,
  // pairNum > 0 = dang hoi "Them Den N?" (OK them, Back bo), pairFull = vua tu choi vi da du 7 thiet bi.
  bool pairOpen = false, pairFull = false;
  int pairLeft = 0;
  int pairNum = 0;
  bool confirm = false;  // the chon cho mang sel-1: Noi / Quen
  int confirmSel = 0;    // 0 = Noi, 1 = Quen (mac dinh Noi)
  std::string confirmSsid;  // SSID cua mang luc mo the: Noi/Quen luon nhac dung mang nay, du danh sach co doi
  UiAct act;
  Env env;
  TimeSource timeSrc;    // nguon gio (NTP hoac PC); tick() day Env.minutes/date moi giay
  uint32_t clockAt = 0;  // millis() den luot cap nhat gio ke tiep
  bool clockShown = false;

  void press(Key k, uint32_t now);
  // Dong the Noi/Quen neu mang sel-1 khong con la confirmSsid (danh sach doi vi USB/PC). uiSync goi moi khung.
  void checkConfirm();
  void addNote(Notification n, uint32_t now);  // toi da 20, moi nhat truoc
  void tick(uint32_t now);                     // vao cho
  int unread() const;
};
