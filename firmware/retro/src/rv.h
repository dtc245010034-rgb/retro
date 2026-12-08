// Giai nen anh/GIF dinh dang RV1 (xem plan chang 5). Khong dung header Arduino: bien dich duoc tren host.
// Doc qua bo dem 512 byte co dinh, khong cap phat dong.
#pragma once
#include <stddef.h>
#include <stdint.h>

constexpr int kRvW = 160, kRvH = 128;
constexpr uint32_t kRvPixels = kRvW * kRvH;  // 20480
constexpr uint16_t kRvMaxFrames = 120;

// Nguon byte (file tren LittleFS, bo nho trong test...).
struct RvSrc {
  virtual size_t read(uint8_t* b, size_t n) = 0;
  virtual bool rewind() = 0;
  virtual size_t size() = 0;
  virtual ~RvSrc() {}
};

class RvReader {
 public:
  // Doc va kiem header; tu dung khung dau. src phai song lau hon reader.
  bool open(RvSrc& src);
  uint16_t frames() const { return nFrames_; }
  // Giai khung ke vao px (kRvPixels diem), giu diem bi bo qua. Het khung thi tu quay ve khung dau
  // (khung dau luon ve len nen den). Tra false neu du lieu sai, va tu do cung false cho den khi open() lai.
  bool next(uint16_t* px, uint16_t& delayMs);

 private:
  RvSrc* src_ = nullptr;
  uint16_t nFrames_ = 0, idx_ = 0;
  bool err_ = false;    // loi dinh: next() sai roi thi tra false mai den khi open() lai
  uint32_t pos_ = 0;    // byte da doc tu dau file (tinh ca bo dem da tieu thu)
  uint32_t total_ = 0;
  uint8_t buf_[512];
  size_t bufLen_ = 0, bufPos_ = 0;

  bool getByte(uint8_t& b);
  bool getU16(uint16_t& v);
  bool readHeader();
  friend bool rvDecodeFrame(RvReader&, uint16_t*, uint16_t&);
};

// Duyet het file de kiem tra, khong can bo dem diem anh. frames = so khung khi hop le.
bool rvValidate(RvSrc& src, uint16_t& frames);
