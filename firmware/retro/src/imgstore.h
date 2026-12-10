// Kho anh tren dock (Task 17): file RV1 trong /img/ tren LittleFS, danh muc /img/index.json.
// Logic thuan tuy (test tren may) qua lop ImgFs truu tuong; ban that boc LittleFS (chi tren board).
// File tai do duoc ghi vao /img/.tmp roi doi ten, nen anh cu khong bao gio bi de hay hong giua chung.
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "rv.h"

constexpr size_t kImgMaxItems = 32;
constexpr uint32_t kImgMaxSize = 1048576;  // 1 MiB moi file
constexpr size_t kImgMaxChunk = 1024;
constexpr size_t kImgNameMax = 40;           // ky tu (code point)
constexpr uint64_t kImgReserve = 16384;      // de danh cho LittleFS (index, copy-on-write)
constexpr uint32_t kImgIdleMs = 30000;       // 30 s khong co chunk thi bo dang

enum class ImgErr : uint8_t { Ok, TooBig, Full, NoSpace, BadName, Offset, NoUpload, Crc, Format, Size, NoFile, Order, Io, NoFs };
const char* imgErrName(ImgErr e);  // chuoi dung trong tra loi USB ("too big", "no space", ...)

// CRC32 IEEE (zlib). Goi lan dau voi crc = 0, noi tiep bang gia tri tra ve.
uint32_t crc32Update(uint32_t crc, const uint8_t* d, size_t n);

struct ImgWriter {
  virtual bool write(const uint8_t* d, size_t n) = 0;  // false = loi hoac day
  virtual bool close() = 0;
  virtual ~ImgWriter() {}
};

// Ten file tuong doi voi /img (".tmp", "7.rv", "index.json").
struct ImgFs {
  virtual std::unique_ptr<ImgWriter> create(const std::string& name) = 0;  // cat ngan neu da co
  virtual std::unique_ptr<RvSrc> open(const std::string& name) = 0;       // nullptr neu khong co
  virtual bool readAll(const std::string& name, std::string& out) = 0;
  virtual bool writeAll(const std::string& name, const std::string& data) = 0;
  virtual bool rename(const std::string& from, const std::string& to) = 0;  // de len dich
  virtual bool remove(const std::string& name) = 0;
  virtual bool exists(const std::string& name) = 0;
  virtual size_t fileSize(const std::string& name) = 0;
  virtual std::vector<std::string> list() = 0;
  virtual uint64_t total() = 0;
  virtual uint64_t used() = 0;
  virtual ~ImgFs() {}
};

struct ImgItem {
  int file = 0;
  std::string name;
  uint32_t size = 0;
  uint16_t frames = 0;
};

class ImgStore {
 public:
  // Don file tam, bo muc mat file, xoa file la; index hong thi dung lai tu cac file .rv hop le (ten rong).
  bool begin(ImgFs& fs);
  ImgErr start(const std::string& name, uint32_t size, uint32_t crc, uint32_t now);
  ImgErr chunk(uint32_t off, const uint8_t* data, size_t len, uint32_t now, uint32_t& have);  // have: luon duoc gan
  ImgErr finish(int& file);
  void abort();
  void tick(uint32_t now);  // bo dang sau kImgIdleMs khong co chunk
  bool mounted() const { return fs_ != nullptr; }  // false: chua/khong gan duoc LittleFS, img_* tra "no fs"
  bool uploading() const { return active_; }
  int pct() const { return active_ && size_ ? (int)((uint64_t)have_ * 100 / size_) : -1; }  // tien do nhan 0..100, -1 khi khong nhan
  const std::vector<ImgItem>& items() const { return items_; }
  ImgErr del(int file);
  ImgErr order(const std::vector<int>& files);
  // Nguon doc de giai nen; store giu, hop le den lan openReader/del/abort ke tiep.
  bool openReader(int file, RvSrc*& out);
  void closeReader() { reader_.reset(); readerFile_ = 0; }  // tra file dang mo (man cho roi di)
  int readerFile() const { return readerFile_; }          // file dang mo de doc, 0 neu khong (del/begin dong no)
  uint64_t total() const { return fs_ ? fs_->total() : 0; }
  uint64_t used() const { return fs_ ? fs_->used() : 0; }
  uint64_t freeBytes() const;  // total - used - kImgReserve (>= 0)

 private:
  ImgFs* fs_ = nullptr;
  std::vector<ImgItem> items_;
  int nextFile_ = 1;
  bool active_ = false;
  std::unique_ptr<ImgWriter> w_;
  std::string name_;
  uint32_t size_ = 0, crc_ = 0, want_ = 0, have_ = 0, last_ = 0;
  std::unique_ptr<RvSrc> reader_;
  int readerFile_ = 0;

  bool saveIndex();  // ghi qua file tam roi doi ten
  void rebuild();
};

#ifdef ARDUINO
// Gan LittleFS (partition "storage", tu dinh dang neu hong) va tra ImgFs bao /img. nullptr neu khong gan duoc.
ImgFs* imgFsMount();
#endif
