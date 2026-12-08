// Giao thuc USB: JSON moi dong. Thuan tuy (ArduinoJson + Model), test tren may; phan cung goi qua ProtoHost.
//   Vao:  {"id":7,"cmd":"hello|status|notify|set|beep",...}
//   Ra:   {"id":7,"ok":true,...}  hoac  {"id":7,"ok":false,"err":"..."}   (id lap lai nguyen dang; thieu thi null)
//   Su kien tu dock (khong tra loi lenh nao): {"evt":"hello","device":"retro","fw":"0.4.1"} luc khoi dong.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include "model.h"

#define RETRO_FW "0.4.1"

// Phan cung ma lenh can toi. retro.ino cai that, test cai gia.
struct ProtoHost {
  virtual ~ProtoHost() = default;
  virtual void beep(uint16_t ms) = 0;
  virtual void settingsChanged() = 0;  // m.cfg vua doi (da sanitize): ap dung den nen, hen luu
  // So do he thong cho "status": heap trong, heap thap nhat, khoi lien lon nhat, giay da chay, thoi gian ve (us),
  // so lan luu NVS loi lien tiep (0 = tot).
  struct Stats { uint32_t heap = 0, minHeap = 0, maxBlock = 0, up = 0, uiUs = 0, drawUs = 0, saveErr = 0; };
  virtual Stats stats() = 0;
};

constexpr size_t kMaxLine = 2048;

// Gom byte thanh dong. Dong dai qua kMaxLine bi bo tu cho tran den het dong va bao TooLong mot lan.
class LineReader {
 public:
  enum class Res { None, Line, TooLong };
  Res feed(char c);
  const std::string& line() const { return buf_; }

 private:
  std::string buf_;
  bool over_ = false;
  bool done_ = false;  // lan feed truoc vua tra Line: xoa buf_ truoc khi nhan byte moi
};

// Xu ly mot dong lenh, tra dong tra loi (khong co '\n').
std::string handleLine(const std::string& line, Model& m, ProtoHost& host, uint32_t now);
std::string tooLongReply();
std::string helloEvent();
