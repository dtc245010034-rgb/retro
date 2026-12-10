// Giao thuc USB: JSON moi dong. Thuan tuy (ArduinoJson + Model), test tren may; phan cung goi qua ProtoHost.
//   Vao:  {"id":7,"cmd":"hello|status|notify|set|beep|wifi_add|wifi_forget|wifi_list|wifi_scan|img_begin|img_chunk|img_end|img_abort|img_list|img_del|img_order",...}
//   Ra:   {"id":7,"ok":true,...}  hoac  {"id":7,"ok":false,"err":"..."}   (id lap lai nguyen dang; thieu thi null)
//   Su kien tu dock (khong tra loi lenh nao): {"evt":"hello","device":"retro","fw":"0.7"} luc khoi dong.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "blelink.h"
#include "imgstore.h"
#include "model.h"
#include "wifimgr.h"

// Ghi chu img_chunk: host PHAI cho tra loi (stop-and-wait), khong pipeline. Ghi/xoa flash khoa ngat UART, FIFO 128 byte
// tran sau ~1,4 ms o 921600 baud nen gui chunk ke tiep khi chua co ack se mat byte. Muon nhanh hon thi tang kImgMaxChunk.
#define RETRO_FW "0.7"

// Phan cung ma lenh can toi. retro.ino cai that, test cai gia.
struct ProtoHost {
  virtual ~ProtoHost() = default;
  virtual void beep(uint16_t ms) = 0;
  virtual void settingsChanged() = 0;  // m.cfg vua doi (da sanitize): ap dung den nen, hen luu
  // So do he thong cho "status": heap trong, heap thap nhat, khoi lien lon nhat, giay da chay, thoi gian ve (us),
  // so lan luu NVS loi lien tiep (0 = tot), byte stack con trong thap nhat cua task HTTPS (-1 = task khong chay).
  struct Stats { uint32_t heap = 0, minHeap = 0, maxBlock = 0, up = 0, uiUs = 0, drawUs = 0, saveErr = 0; int fetchStack = -1; };
  virtual Stats stats() = 0;
  virtual WifiMgr& wifi() = 0;    // danh sach mang + may trang thai; net.cpp thi hanh
  virtual ImgStore& img() = 0;    // kho anh (LittleFS); chua gan duoc thi cac lenh img_* tra "no fs"
  virtual ChanGate& gate() = 0;   // cong gac phien tai anh giua USB va BLE
  virtual bool wifiScan() = 0;    // bat dau quet khong chan; ket qua toi qua su kien "scan". false = khong quet duoc
};

constexpr size_t kMaxLine = 2048;

// Gom byte thanh dong. Dong dai qua kMaxLine bi bo tu cho tran den het dong va bao TooLong mot lan.
class LineReader {
 public:
  enum class Res { None, Line, TooLong };
  Res feed(char c);
  const std::string& line() const { return buf_; }
  // Bo dong dang doan do va bo ca den het dong (bao TooLong mot lan): dung khi mat byte giua dong.
  void discardLine() { over_ = true; buf_.clear(); done_ = false; }

 private:
  std::string buf_;
  bool over_ = false;
  bool done_ = false;  // lan feed truoc vua tra Line: xoa buf_ truoc khi nhan byte moi
};

// Xu ly mot dong lenh, tra dong tra loi (khong co '\n').
// ch = kenh nhan lenh; kenh Ble chi duoc cac lenh trong bleAllowed va bi cong gac chan khi kenh khac dang tai anh.
std::string handleLine(const std::string& line, Model& m, ProtoHost& host, uint32_t now, Chan ch = Chan::Usb);
std::string tooLongReply();
std::string helloEvent();
// {"evt":"wifi","state":..,"reason":N}: moi lan doi trang thai Wi-Fi
std::string wifiEvent(WifiState st, int reason);
// {"evt":"scan","nets":[{"ssid","rssi","open"}]}: SSID qua cleanText (bo emoji/ky tu la)
std::string scanEvent(const std::vector<ScanNet>& nets);
