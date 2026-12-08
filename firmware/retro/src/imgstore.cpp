#include "imgstore.h"
#include <ArduinoJson.h>
#include <algorithm>
#include <cstdlib>
#include "text.h"

const char* imgErrName(ImgErr e) {
  switch (e) {
    case ImgErr::Ok: return "ok";
    case ImgErr::TooBig: return "too big";
    case ImgErr::Full: return "full";
    case ImgErr::NoSpace: return "no space";
    case ImgErr::BadName: return "bad name";
    case ImgErr::Offset: return "offset";
    case ImgErr::NoUpload: return "no upload";
    case ImgErr::Crc: return "crc";
    case ImgErr::Format: return "format";
    case ImgErr::Size: return "size";
    case ImgErr::NoFile: return "no file";
    case ImgErr::Order: return "order";
    case ImgErr::Io: return "io";
    case ImgErr::NoFs: return "no fs";
  }
  return "io";
}

uint32_t crc32Update(uint32_t crc, const uint8_t* d, size_t n) {
  static uint32_t table[256];
  static bool init = false;
  if (!init) {
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
      table[i] = c;
    }
    init = true;
  }
  crc = ~crc;
  for (size_t i = 0; i < n; ++i) crc = table[(crc ^ d[i]) & 0xFF] ^ (crc >> 8);
  return ~crc;
}

namespace {

const char* const kTmp = ".tmp";
const char* const kIndex = "index.json";
const char* const kIndexTmp = "index.json.tmp";

// Ten hop le: UTF-8 dung, 1..kImgNameMax ky tu, khong ky tu dieu khien.
bool nameOk(const std::string& s) {
  size_t chars = 0;
  for (size_t i = 0; i < s.size();) {
    const uint8_t c = (uint8_t)s[i];
    size_t n;
    if (c < 0x20 || c == 0x7F) return false;
    if (c < 0x80) n = 1;
    else if (c >= 0xC2 && c <= 0xDF) n = 2;
    else if (c >= 0xE0 && c <= 0xEF) n = 3;
    else if (c >= 0xF0 && c <= 0xF4) n = 4;
    else return false;
    if (i + n > s.size()) return false;
    for (size_t k = 1; k < n; ++k)
      if (((uint8_t)s[i + k] & 0xC0) != 0x80) return false;
    if (n == 2 && c == 0xC2 && (uint8_t)s[i + 1] < 0xA0) return false;  // C1 dieu khien
    i += n;
    if (++chars > kImgNameMax) return false;
  }
  return chars > 0;
}

std::string fileName(int file) { return std::to_string(file) + ".rv"; }

// "12.rv" -> 12; khac -> 0
int fileNo(const std::string& n) {
  if (n.size() < 4 || n.compare(n.size() - 3, 3, ".rv") != 0) return 0;
  long v = 0;
  for (size_t i = 0; i + 3 < n.size(); ++i) {
    if (n[i] < '0' || n[i] > '9' || v > 100000000) return 0;
    v = v * 10 + (n[i] - '0');
  }
  return (int)v;
}

}  // namespace

uint64_t ImgStore::freeBytes() const {
  if (!fs_) return 0;
  const uint64_t t = fs_->total(), u = fs_->used();
  return t > u + kImgReserve ? t - u - kImgReserve : 0;
}

// Kich thuoc can trong that: lam tron len khoi 4 KiB + con tro CTZ (~1 khoi / MiB) + 1 khoi cho index.json/.tmp (copy-on-write).
static uint64_t needBytes(uint32_t size) { return ((uint64_t)size + 4095) / 4096 * 4096 + size / 512 + 4096; }

bool ImgStore::saveIndex() {
  JsonDocument d;
  JsonArray a = d.to<JsonArray>();
  for (const ImgItem& it : items_) {
    JsonObject o = a.add<JsonObject>();
    o["file"] = it.file;
    o["name"] = it.name;
    o["size"] = it.size;
    o["frames"] = it.frames;
  }
  std::string s;
  serializeJson(d, s);
  if (!fs_->writeAll(kIndexTmp, s)) { fs_->remove(kIndexTmp); return false; }
  if (!fs_->rename(kIndexTmp, kIndex)) { fs_->remove(kIndexTmp); return false; }
  return true;
}

void ImgStore::rebuild() {
  items_.clear();
  std::vector<int> nos;
  for (const std::string& n : fs_->list()) {
    const int f = fileNo(n);
    if (f > 0) nos.push_back(f);
  }
  std::sort(nos.begin(), nos.end());
  for (int f : nos) {
    std::unique_ptr<RvSrc> src = fs_->open(fileName(f));
    uint16_t frames = 0;
    if (!src || items_.size() >= kImgMaxItems || !rvValidate(*src, frames)) continue;  // file thua/hong: bi xoa o buoc don
    ImgItem it;
    it.file = f;
    it.size = (uint32_t)fs_->fileSize(fileName(f));
    it.frames = frames;
    items_.push_back(it);
  }
}

bool ImgStore::begin(ImgFs& fs) {
  fs_ = &fs;
  active_ = false;
  w_.reset();
  reader_.reset();
  readerFile_ = 0;
  items_.clear();
  fs_->remove(kTmp);
  bool dirty = false;
  std::string txt;
  JsonDocument d;
  bool parsed = fs_->readAll(kIndex, txt) && !deserializeJson(d, txt) && d.is<JsonArray>();
  if (parsed) {
    for (JsonObjectConst o : d.as<JsonArrayConst>()) {
      if (!o["file"].is<int>() || !o["name"].is<const char*>() || !o["size"].is<uint32_t>() || !o["frames"].is<int>()) { parsed = false; break; }
      ImgItem it;
      it.file = o["file"].as<int>();
      it.name = o["name"].as<const char*>();
      it.size = o["size"].as<uint32_t>();
      it.frames = (uint16_t)o["frames"].as<int>();
      bool dup = false;
      for (const ImgItem& x : items_) dup |= x.file == it.file;
      if (it.file <= 0 || dup || items_.size() >= kImgMaxItems || !fs_->exists(fileName(it.file)) || fs_->fileSize(fileName(it.file)) != it.size) {
        dirty = true;  // muc mat file / khong khop: bo
        continue;
      }
      items_.push_back(it);
    }
  }
  if (!parsed) { rebuild(); dirty = true; }
  // xoa file la
  for (const std::string& n : fs_->list()) {
    if (n == kIndex) continue;
    bool keep = false;
    for (const ImgItem& it : items_) keep |= n == fileName(it.file);
    if (!keep) fs_->remove(n);
  }
  nextFile_ = 1;
  for (const ImgItem& it : items_) nextFile_ = std::max(nextFile_, it.file + 1);
  if (dirty) saveIndex();  // loi ghi: lan khoi dong sau dung lai tiep
  return true;
}

void ImgStore::abort() {
  if (!fs_) return;
  if (active_ || w_) {
    if (w_) w_->close();
    w_.reset();
    fs_->remove(kTmp);
  }
  active_ = false;
}

ImgErr ImgStore::start(const std::string& name, uint32_t size, uint32_t crc, uint32_t now) {
  if (!fs_) return ImgErr::NoFs;
  abort();
  if (!nameOk(name)) return ImgErr::BadName;
  // ten qua cleanText (NFC, bo dieu khien/bidi/ky tu la); luu dang da loc; rong sau khi loc thi tu choi
  const std::string clean = cleanText(name, kImgNameMax * 4);
  if (clean.empty() || !nameOk(clean)) return ImgErr::BadName;
  if (size == 0 || size > kImgMaxSize) return ImgErr::TooBig;
  if (items_.size() >= kImgMaxItems) return ImgErr::Full;
  if (needBytes(size) > freeBytes()) return ImgErr::NoSpace;
  w_ = fs_->create(kTmp);
  if (!w_) { fs_->remove(kTmp); return ImgErr::Io; }
  active_ = true;
  name_ = clean;
  size_ = size;
  want_ = crc;
  crc_ = 0;
  have_ = 0;
  last_ = now;
  return ImgErr::Ok;
}

ImgErr ImgStore::chunk(uint32_t off, const uint8_t* data, size_t len, uint32_t now, uint32_t& have) {
  have = active_ ? have_ : 0;
  if (!active_) return ImgErr::NoUpload;
  if (len > kImgMaxChunk) return ImgErr::TooBig;
  if (off != have_) return ImgErr::Offset;
  if (len > size_ - have_) return ImgErr::TooBig;
  if (len && !w_->write(data, len)) {
    abort();  // loi ghi (day...): bo phien, anh cu con nguyen
    have = 0;
    return ImgErr::Io;
  }
  crc_ = crc32Update(crc_, data, len);
  have_ += (uint32_t)len;
  have = have_;
  last_ = now;
  return ImgErr::Ok;
}

ImgErr ImgStore::finish(int& file) {
  if (!active_) return ImgErr::NoUpload;
  if (have_ != size_) { abort(); return ImgErr::Size; }
  const bool closed = w_->close();
  w_.reset();
  if (!closed) { abort(); return ImgErr::Io; }
  if (crc_ != want_) { abort(); return ImgErr::Crc; }
  uint16_t frames = 0;
  {
    std::unique_ptr<RvSrc> src = fs_->open(kTmp);
    if (!src || !rvValidate(*src, frames)) { src.reset(); abort(); return ImgErr::Format; }
  }
  const int f = nextFile_;
  if (!fs_->rename(kTmp, fileName(f))) { abort(); return ImgErr::Io; }
  active_ = false;
  ImgItem it;
  it.file = f;
  it.name = name_;
  it.size = size_;
  it.frames = frames;
  items_.push_back(it);
  if (!saveIndex()) {
    items_.pop_back();
    fs_->remove(fileName(f));
    return ImgErr::Io;
  }
  ++nextFile_;
  file = f;
  return ImgErr::Ok;
}

void ImgStore::tick(uint32_t now) {
  if (active_ && (uint32_t)(now - last_) > kImgIdleMs) abort();
}

ImgErr ImgStore::del(int file) {
  if (!fs_) return ImgErr::NoFs;
  size_t i = 0;
  while (i < items_.size() && items_[i].file != file) ++i;
  if (i == items_.size()) return ImgErr::NoFile;
  if (readerFile_ == file) { reader_.reset(); readerFile_ = 0; }
  const ImgItem keep = items_[i];
  items_.erase(items_.begin() + i);
  if (saveIndex()) {
    fs_->remove(fileName(file));  // index da ghi: neu mat dien o day, begin() don file la
    return ImgErr::Ok;
  }
  // Day bo nho: khong ghi noi index tam. Xoa file truoc de giai phong cho roi ghi lai (mat dien giua chung: begin() bo muc mat file).
  fs_->remove(fileName(file));
  if (!saveIndex()) {
    // file da xoa; index tren flash con muc cu, begin() lan sau se bo no. Bo nho trong da dung.
  }
  return ImgErr::Ok;
}

ImgErr ImgStore::order(const std::vector<int>& files) {
  if (!fs_) return ImgErr::NoFs;
  if (files.size() != items_.size()) return ImgErr::Order;
  std::vector<ImgItem> ni;
  for (int f : files) {
    size_t i = 0;
    while (i < items_.size() && items_[i].file != f) ++i;
    if (i == items_.size()) return ImgErr::Order;
    for (const ImgItem& x : ni) if (x.file == f) return ImgErr::Order;
    ni.push_back(items_[i]);
  }
  std::vector<ImgItem> old;
  old.swap(items_);
  items_ = ni;
  if (!saveIndex()) { items_ = old; return ImgErr::Io; }
  return ImgErr::Ok;
}

bool ImgStore::openReader(int file, RvSrc*& out) {
  if (!fs_) return false;
  for (const ImgItem& it : items_) {
    if (it.file != file) continue;
    reader_ = fs_->open(fileName(file));
    readerFile_ = reader_ ? file : 0;
    out = reader_.get();
    return reader_ != nullptr;
  }
  return false;
}

#ifdef ARDUINO
#include <FS.h>
#include <LittleFS.h>

namespace {

struct LfsWriter : ImgWriter {
  File f;
  std::string path;
  size_t written = 0;
  bool write(const uint8_t* d, size_t n) override {
    if (!f || f.write(d, n) != n) return false;
    written += n;
    return true;
  }
  // File::close() la void: loi o lan day cache cuoi chi hien khi dong, nen mo lai va so kich thuoc voi so byte da ghi.
  bool close() override {
    if (!f) return false;
    f.flush();
    f.close();
    File g = LittleFS.open(path.c_str(), "r");
    if (!g) return false;
    const size_t sz = g.size();
    g.close();
    return sz == written;
  }
  ~LfsWriter() override { if (f) f.close(); }
};

struct LfsSrc : RvSrc {
  File f;
  size_t read(uint8_t* b, size_t n) override { return f ? f.read(b, n) : 0; }
  bool rewind() override { return f && f.seek(0); }
  size_t size() override { return f ? f.size() : 0; }
  ~LfsSrc() override { if (f) f.close(); }
};

struct LfsImg : ImgFs {
  static std::string path(const std::string& n) { return "/img/" + n; }
  std::unique_ptr<ImgWriter> create(const std::string& n) override {
    std::unique_ptr<LfsWriter> w(new LfsWriter());
    w->path = path(n);
    w->f = LittleFS.open(w->path.c_str(), "w");
    if (!w->f) return nullptr;
    return std::unique_ptr<ImgWriter>(w.release());
  }
  std::unique_ptr<RvSrc> open(const std::string& n) override {
    std::unique_ptr<LfsSrc> s(new LfsSrc());
    s->f = LittleFS.open(path(n).c_str(), "r");
    if (!s->f || s->f.isDirectory()) return nullptr;
    return std::unique_ptr<RvSrc>(s.release());
  }
  bool readAll(const std::string& n, std::string& out) override {
    File f = LittleFS.open(path(n).c_str(), "r");
    if (!f || f.isDirectory()) return false;
    out.clear();
    uint8_t b[256];
    size_t k;
    while ((k = f.read(b, sizeof b)) > 0) out.append((const char*)b, k);
    f.close();
    return true;
  }
  bool writeAll(const std::string& n, const std::string& d) override {
    File f = LittleFS.open(path(n).c_str(), "w");
    if (!f) return false;
    const bool ok = f.write((const uint8_t*)d.data(), d.size()) == d.size();
    f.flush();
    f.close();
    return ok && fileSize(n) == d.size();  // close() khong bao loi: kiem lai kich thuoc, khong de rename file cat ngan
  }
  bool rename(const std::string& a, const std::string& b) override { return LittleFS.rename(path(a).c_str(), path(b).c_str()); }
  bool remove(const std::string& n) override { return LittleFS.remove(path(n).c_str()); }
  bool exists(const std::string& n) override { return LittleFS.exists(path(n).c_str()); }
  size_t fileSize(const std::string& n) override {
    File f = LittleFS.open(path(n).c_str(), "r");
    if (!f) return 0;
    const size_t s = f.size();
    f.close();
    return s;
  }
  std::vector<std::string> list() override {
    std::vector<std::string> v;
    File d = LittleFS.open("/img");
    if (!d || !d.isDirectory()) return v;
    for (File e = d.openNextFile(); e; e = d.openNextFile()) {
      std::string n = e.name();
      const size_t k = n.rfind('/');
      if (k != std::string::npos) n = n.substr(k + 1);
      if (!e.isDirectory()) v.push_back(n);
      e.close();
    }
    d.close();
    return v;
  }
  uint64_t total() override { return LittleFS.totalBytes(); }
  uint64_t used() override { return LittleFS.usedBytes(); }
};

}  // namespace

ImgFs* imgFsMount() {
  static LfsImg fs;
  static bool ok = false, tried = false;
  if (!tried) {
    tried = true;
    ok = LittleFS.begin(true, "/littlefs", 10, "storage");  // hong thi tu dinh dang
    if (ok && !LittleFS.exists("/img")) ok = LittleFS.mkdir("/img");
  }
  return ok ? &fs : nullptr;
}
#endif
