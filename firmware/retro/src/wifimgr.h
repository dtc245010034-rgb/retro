// Quan ly Wi-Fi: thuan tuy, khong cham radio (chay duoc tren may). net.cpp doc tick()/target() roi ra lenh cho radio.
// Mat khau chi nam trong WifiNet::pass; khong bao gio ghi vao log, status hay su kien.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct WifiNet { std::string ssid, pass; };
enum class WifiState : uint8_t { Off, NoSaved, Connecting, Connected, Failed };
enum class WifiErr : uint8_t { None, BadPass, NoAp, Other };

// 15/202/204 -> BadPass, 201 -> NoAp, 0 -> None, con lai -> Other.
// Ma 0 va 36 da gap tren mang noi duoc sau do: khong bao gio ket luan sai mat khau tu chung.
WifiErr classifyReason(int reason);

// Vach song tu RSSI (dBm): >= -60 -> 3, >= -70 -> 2, >= -80 -> 1, con lai 0 (0 = khong co so lieu).
inline int barsFromRssi(int rssi) { return rssi == 0 ? 0 : rssi >= -60 ? 3 : rssi >= -70 ? 2 : rssi >= -80 ? 1 : 0; }

const char* wifiStateName(WifiState s);  // "off" "nosaved" "connecting" "connected" "failed"
const char* wifiErrName(WifiErr e);      // "none" "badpass" "noap" "other"

// Mot mang thay duoc khi quet.
struct ScanNet { std::string ssid; int rssi = 0; bool open = false; };

constexpr size_t kWifiMaxNets = 5;

class WifiMgr {
 public:
  enum class Act : uint8_t { None, Begin, Disconnect };

  // SSID 1..32 byte (khong chua NUL), mat khau rong (mang mo) hoac 8..63 ky tu. Sai thi false.
  // Trung SSID thi thay mat khau (giu vi tri, xoa dau "sai mat khau"); day 5 thi bo mang cu nhat.
  bool add(const std::string& ssid, const std::string& pass);
  bool forget(const std::string& ssid);
  // Nguoi dung chon mang tu danh sach: noi mang do ngay (ngat mang dang noi, xoa dau "sai mat khau"). false: khong co mang do hoac Wi-Fi tat.
  bool connectTo(const std::string& ssid, uint32_t now);
  void setEnabled(bool on, uint32_t now);
  bool enabled() const { return enabled_; }
  void onConnected(uint32_t now);
  // ma ly do ngat. Ma 8 (chinh minh ngat) bi bo qua, tru khi dang Connected (AP ngat: thu lai).
  void onDisconnected(int reason, uint32_t now);
  // Goi moi vong. Begin: net.cpp phai noi toi target(). Disconnect: ngat radio.
  Act tick(uint32_t now);
  const WifiNet* target() const;
  WifiState state() const { return state_; }
  WifiErr lastErr() const { return err_; }
  int lastReason() const { return reason_; }
  const std::vector<WifiNet>& nets() const { return nets_; }
  uint32_t rev() const { return rev_; }  // tang moi khi danh sach mang doi (de net.cpp luu NVS)

  static constexpr uint32_t kAttemptMs = 20000;  // moi mang cho toi da 20 s
  static constexpr uint32_t kRetryMs = 2000;     // ngat giua luc noi: thu lai cung mang sau 2 s (trong khung 20 s)

 private:
  struct Meta { uint8_t strikes = 0; bool dropped = false; };
  int indexOf(const std::string& ssid) const;
  Act newRound(uint32_t now);
  Act startNext(uint32_t now);
  void endRound(uint32_t now);
  bool allDropped() const;

  std::vector<WifiNet> nets_;
  std::vector<Meta> meta_;  // song song voi nets_
  std::vector<std::string> order_;  // thu tu thu cua vong hien tai
  int cur_ = -1;            // vi tri trong order_
  std::string lastOk_;
  WifiState state_ = WifiState::NoSaved;
  WifiErr err_ = WifiErr::None;
  int reason_ = 0;
  bool enabled_ = true, needRound_ = false, pendDisc_ = false, advance_ = false, retry_ = false;
  uint32_t attemptAt_ = 0, retryAt_ = 0, restUntil_ = 0, rev_ = 0;
  int rests_ = 0;
};
