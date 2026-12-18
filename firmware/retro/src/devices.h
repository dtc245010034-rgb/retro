// So thiet bi ESP-NOW, hang doi lenh SET va cua so ghep: thuan tuy, thoi gian truyen vao (millis, chiu duoc tran).
// Chang 8 (Zigbee) cam them nguon vao cung so thiet bi nen DevRec khong gan voi ESP-NOW qua chat.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

constexpr size_t kMaxDevs = 7;  // gioi han peer ma hoa cua core 4.0

struct DevRec {
  uint8_t mac[6] = {0};
  uint8_t lmk[16] = {0};  // khoa ma hoa: khong bao gio in ra Serial/log/status
  uint8_t num = 0;        // so hien thi "Den N" (nho nhat chua dung, tu 1)
  bool on = false;
  uint8_t color = 0;      // 0..6
  uint32_t lastSeen = 0;  // millis luc nhan STATE cuoi (khong luu)
  bool ok = false;        // false = "Khong phan hoi" (khong luu; true khi them moi)
};

class DevStore {
 public:
  int find(const uint8_t mac[6]) const;  // -1 neu khong co
  // Them thiet bi, dat lastSeen = now, ok = true. MAC da co: giu so cu, cap nhat LMK, lam moi lastSeen/ok, tra chi so cu.
  // Day (7): -1.
  int add(const uint8_t mac[6], const uint8_t lmk[16], uint32_t now);
  // So hien thi se dung neu ghep mac nay: so cu neu da co, khong thi nextNum().
  uint8_t numFor(const uint8_t mac[6]) const;
  bool full() const { return v_.size() >= kMaxDevs; }
  // Nhan STATE tu thiet bi i: ok = true, lastSeen = now. Tra true neu ok vua doi (false -> true).
  bool seen(int i, uint32_t now);
  // Thiet bi ok ma qua 35 s khong STATE (chiu tran millis) -> ok = false. Tra true neu co gi doi.
  bool tickOffline(uint32_t now);
  size_t size() const { return v_.size(); }
  uint8_t nextNum() const;  // so nho nhat >= 1 chua dung
  DevRec& at(int i) { return v_[i]; }
  const DevRec& at(int i) const { return v_[i]; }
  // Luu: phien ban + so luong + (mac, lmk, num, on, color) + CRC32. Rong -> blob rong hop le.
  std::string blob() const;
  // Nap. Chuoi rong = chua luu gi (true, so rong). Hong/cut/sai CRC/sai phien ban: false va so rong.
  bool load(const std::string& b);

 private:
  // Chi forgetDevice duoc quen: de hang lenh luon duoc dong bo chi so.
  friend bool forgetDevice(DevStore&, class CmdQueue&, int);
  bool forget(int i);  // dich cac muc sau len; false neu i sai
  std::vector<DevRec> v_;
};
constexpr uint32_t kOfflineMs = 35000;

// Hang doi lenh SET: moi thiet bi toi da mot lenh dang cho. Gui lan dau ngay (due), cho STATE why=2 cung seq
// 300 ms, gui lai toi da 3 lan; het thi bao hong (failed) va thiet bi giu trang thai cu.
constexpr uint32_t kCmdWaitMs = 300;
constexpr int kCmdResends = 3;
class CmdQueue {
 public:
  struct Out { int dev = -1; uint16_t seq = 0; bool on = false; uint8_t color = 0; };
  // Xep lenh moi cho thiet bi dev (thay lenh cu cua no). Tra seq cua lenh.
  uint16_t send(int dev, bool on, uint8_t color, uint32_t now);
  // STATE why=2 tu thiet bi dev: seq khop thi xong lenh (true), khac thi bo (false).
  bool onState(int dev, uint16_t seq, uint32_t now);
  // Co goi can gui (lan dau hoac gui lai) khong; goi lap den khi false.
  bool due(uint32_t now, Out& resend);
  // Lenh nao vua het luot: tra true va dev, moi lan mot cai.
  bool failed(int& dev);
  // Thiet bi dev bi quen: bo lenh cua no, doi chi so cac thiet bi sau.
  void onForget(int dev);
  bool pending(int dev) const;

 private:
  struct E { int dev; uint16_t seq; bool on; uint8_t color; int sent; uint32_t next; };
  std::vector<E> q_;
  std::vector<int> failed_;
  uint16_t seq_ = 0;
};

// Quen thiet bi i va dong bo hang lenh (bo lenh cua no, doi chi so cac thiet bi sau). Cach DUY NHAT de quen.
bool forgetDevice(DevStore& s, CmdQueue& q, int i);

// Cua so ghep 60 s. Chi nhan PAIR_REQ khi mo; moi lan mot yeu cau dang hoi.
constexpr uint32_t kPairWinMs = 60000;
class PairWin {
 public:
  enum State : uint8_t { Closed, Open, Asking, Accepted };
  void open(uint32_t now);  // chi co tac dung khi dang Closed
  // true neu nhan yeu cau (cua so Open); dong khac: bo, false. storeFull (va MAC chua ghep, do app tinh):
  // bo yeu cau va bat full() de UI bao "Da du 7 thiet bi".
  bool onReq(const uint8_t mac[6], const uint8_t pub[32], uint32_t now, bool storeFull = false);
  bool full() const { return full_; }
  void clearFull() { full_ = false; }
  bool asking() const { return st_ == Asking; }
  bool isOpen() const { return st_ == Open || st_ == Asking; }
  void accept();  // Asking -> Accepted (app doc mac/pub roi done())
  void reject();  // dong cua so (bo yeu cau neu co)
  void tick(uint32_t now);  // het 60 s thi dong
  bool accepted() const { return st_ == Accepted; }
  void done() { if (st_ == Accepted) st_ = Closed; }
  State state() const { return st_; }
  int secondsLeft(uint32_t now) const;  // 0 khi dong
  const uint8_t* mac() const { return mac_; }
  const uint8_t* pub() const { return pub_; }

 private:
  State st_ = Closed;
  bool full_ = false;
  uint32_t openAt_ = 0;
  uint8_t mac_[6] = {0};
  uint8_t pub_[32] = {0};
};
