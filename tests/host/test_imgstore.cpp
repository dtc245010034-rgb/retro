// Test kho anh (Task 17): ImgStore tren MemFs.
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include "imgstore.h"
#include "memfs.h"

static int g_checks = 0, g_fail = 0;
#define CHECK(c)                                                       \
  do {                                                                 \
    ++g_checks;                                                        \
    if (!(c)) { std::printf("FAIL dong %d: %s\n", __LINE__, #c); ++g_fail; } \
  } while (0)

typedef std::vector<uint8_t> Bytes;
static Bytes load(const std::string& name) {
  std::ifstream f("tests/host/data/rv/" + name, std::ios::binary);
  return Bytes(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}
static uint32_t crcOf(const Bytes& b) { return crc32Update(0, b.data(), b.size()); }

static uint32_t T = 1000;
// Gui tron mot file; crcDelta de lam sai CRC. Tra loi cuoi (start/chunk/finish dau tien loi).
static ImgErr upload(ImgStore& s, const std::string& name, const Bytes& b, int& file, uint32_t crcDelta = 0, size_t chunk = 1024) {
  ImgErr e = s.start(name, (uint32_t)b.size(), crcOf(b) + crcDelta, T);
  if (e != ImgErr::Ok) return e;
  uint32_t have = 0;
  for (size_t off = 0; off < b.size(); off += chunk) {
    size_t n = b.size() - off < chunk ? b.size() - off : chunk;
    e = s.chunk((uint32_t)off, b.data() + off, n, T, have);
    if (e != ImgErr::Ok) return e;
  }
  return s.finish(file);
}

// Anh tinh 1 khung, nhieu mau (tu cac file mau) hoac don sac (nho, ~1 KB)
static Bytes bigImg() { return load("noise.rv"); }
static Bytes smallImg() { return load("solid.rv"); }

int main() {
  const Bytes big = bigImg(), small = smallImg(), anim = load("anim3.rv");
  CHECK(!big.empty() && !small.empty() && anim.size() > 1000);

  // crc32 chuan
  { const char* s = "123456789"; CHECK(crc32Update(0, (const uint8_t*)s, 9) == 0xCBF43926u);
    uint32_t c = crc32Update(0, (const uint8_t*)s, 4); c = crc32Update(c, (const uint8_t*)s + 4, 5); CHECK(c == 0xCBF43926u); }

  // gui tron mot file
  {
    MemFs fs; ImgStore s; CHECK(s.begin(fs));
    CHECK(s.items().empty());
    int f = -1;
    CHECK(upload(s, "Con mèo", anim, f) == ImgErr::Ok);
    CHECK(s.items().size() == 1 && s.items()[0].file == f && s.items()[0].name == "Con mèo" &&
          s.items()[0].size == anim.size() && s.items()[0].frames == 3);
    CHECK(fs.exists(std::to_string(f) + ".rv") && !fs.exists(".tmp") && fs.exists("index.json"));
    int g = -1;
    CHECK(upload(s, "b", small, g) == ImgErr::Ok && g != f && s.items().size() == 2 && s.items()[1].file == g);
    RvSrc* src = nullptr;
    CHECK(s.openReader(f, src) && src && src->size() == anim.size());
    CHECK(!s.openReader(999, src));
    CHECK(s.freeBytes() == fs.total() - fs.used() - 16384);
  }
  // CRC sai
  {
    MemFs fs; ImgStore s; s.begin(fs);
    int f = -1, a = -1;
    CHECK(upload(s, "a", small, a) == ImgErr::Ok);
    const std::string idx = fs.files["index.json"];
    CHECK(upload(s, "x", big, f, 1) == ImgErr::Crc);
    CHECK(!fs.exists(".tmp") && s.items().size() == 1 && fs.files["index.json"] == idx);
    int f2 = -1;  // sau do van gui duoc
    CHECK(upload(s, "x", big, f2) == ImgErr::Ok && s.items().size() == 2);
  }
  // sai dinh dang (dung CRC nhung khong phai RV1), thieu byte (size)
  {
    MemFs fs; ImgStore s; s.begin(fs);
    Bytes junk(500, 7); int f = -1;
    CHECK(upload(s, "j", junk, f) == ImgErr::Format);
    CHECK(!fs.exists(".tmp") && s.items().empty());
    CHECK(s.start("p", 100, 0, T) == ImgErr::Ok);
    uint32_t have; uint8_t z[40] = {0};
    CHECK(s.chunk(0, z, 40, T, have) == ImgErr::Ok && have == 40);
    CHECK(s.finish(f) == ImgErr::Size);
    CHECK(!fs.exists(".tmp"));
    int h; CHECK(s.finish(h) == ImgErr::NoUpload);
  }
  // off sai
  {
    MemFs fs; ImgStore s; s.begin(fs);
    uint32_t have = 0; uint8_t z[100] = {0};
    CHECK(s.chunk(0, z, 10, T, have) == ImgErr::NoUpload);
    CHECK(s.start("o", 1000, 0, T) == ImgErr::Ok);
    CHECK(s.chunk(0, z, 100, T, have) == ImgErr::Ok && have == 100);
    CHECK(s.chunk(50, z, 10, T, have) == ImgErr::Offset && have == 100);
    CHECK(s.chunk(200, z, 10, T, have) == ImgErr::Offset && have == 100);
    CHECK(s.chunk(100, z, 100, T, have) == ImgErr::Ok && have == 200);
    // vuot size: too big, phien van con
    Bytes huge(1024, 0);
    CHECK(s.chunk(200, huge.data(), 801, T, have) == ImgErr::TooBig);
    CHECK(s.chunk(200, huge.data(), 1025, T, have) == ImgErr::TooBig);
    s.abort();
    CHECK(!fs.exists(".tmp"));
    CHECK(s.chunk(0, z, 10, T, have) == ImgErr::NoUpload);
  }
  // begin khi co file tmp thi don; file la bi xoa; muc mat file bi bo
  {
    MemFs fs; int f1, f2;
    { ImgStore s; s.begin(fs); upload(s, "a", small, f1); upload(s, "b", anim, f2); }
    fs.files[".tmp"] = "du";
    fs.files["junk.bin"] = "la";
    fs.files["index.json.tmp"] = "{}";
    CHECK(fs.remove(std::to_string(f1) + ".rv"));  // muc mat file bi bo
    ImgStore s; CHECK(s.begin(fs));
    CHECK(!fs.exists(".tmp") && !fs.exists("junk.bin") && !fs.exists("index.json.tmp"));
    CHECK(s.items().size() == 1 && s.items()[0].file == f2);
    for (auto& it : s.items()) CHECK(fs.exists(std::to_string(it.file) + ".rv"));
    int f; CHECK(upload(s, "c", small, f) == ImgErr::Ok);
    for (auto& it : s.items()) CHECK(it.file != 0);
  }
  // tick bo dang 30 s
  {
    MemFs fs; ImgStore s; s.begin(fs);
    uint8_t z[10] = {0}; uint32_t have;
    CHECK(s.start("t", 100, 0, 5000) == ImgErr::Ok);
    CHECK(s.chunk(0, z, 10, 6000, have) == ImgErr::Ok);
    s.tick(36000); CHECK(fs.exists(".tmp"));
    s.tick(36001); CHECK(!fs.exists(".tmp"));
    CHECK(s.chunk(10, z, 10, 36002, have) == ImgErr::NoUpload);
    // tick lien tuc khi chunk den deu: khong bo
    CHECK(s.start("t", 100, 0, 100000) == ImgErr::Ok);
    CHECK(s.chunk(0, z, 10, 120000, have) == ImgErr::Ok);
    s.tick(149000); CHECK(fs.exists(".tmp"));
    // quay vong millis()
    CHECK(s.start("t", 100, 0, 0xFFFFFF00u) == ImgErr::Ok);
    s.tick(0x100u); CHECK(fs.exists(".tmp"));
  }
  // begin moi huy phien cu
  {
    MemFs fs; ImgStore s; s.begin(fs);
    uint8_t z[10] = {0}; uint32_t have;
    CHECK(s.start("a", 100, 0, T) == ImgErr::Ok && s.chunk(0, z, 10, T, have) == ImgErr::Ok);
    CHECK(s.start("b", 50, 0, T) == ImgErr::Ok);
    CHECK(fs.files[".tmp"].empty());
    CHECK(s.chunk(0, z, 10, T, have) == ImgErr::Ok && have == 10);
  }
  // day cho
  {
    MemFs fs; ImgStore s; s.begin(fs); fs.cap = fs.used() + 16384 + 8197;
    CHECK(s.freeBytes() == 8197);
    CHECK(s.start("a", 3001, 0, T) == ImgErr::Ok);  // can 4096 + 5 + 4096 = 8197 (lam tron khoi + 1 khoi index)
    fs.cap -= 1;
    CHECK(s.start("a", 3000, 0, T) == ImgErr::NoSpace);
    fs.cap += 1;
    CHECK(!fs.exists(".tmp") && fs.files.size() == 1);  // chi index.json
    CHECK(s.start("a", 3000, 0, T) == ImgErr::Ok);
    CHECK(s.start("a", 1048577, 0, T) == ImgErr::TooBig);
    CHECK(s.start("a", 0, 0, T) == ImgErr::TooBig);
  }
  // loi ghi giua chung
  {
    MemFs fs; ImgStore s; s.begin(fs);
    int a; CHECK(upload(s, "cu", small, a) == ImgErr::Ok);
    const std::string idx = fs.files["index.json"], old = fs.files[std::to_string(a) + ".rv"];
    fs.failWriteAfter = fs.written + 20000;
    int f = -1;
    CHECK(upload(s, "moi", big, f) == ImgErr::Io);
    CHECK(!fs.exists(".tmp") && s.items().size() == 1 && fs.files["index.json"] == idx && fs.files[std::to_string(a) + ".rv"] == old);
    uint32_t have; uint8_t z[4] = {0};
    CHECK(s.chunk(0, z, 4, T, have) == ImgErr::NoUpload);  // phien da het
    // ghi index loi sau khi file xong: khong them muc, don file
    fs.failWriteAfter = fs.written + (long)small.size();
    CHECK(upload(s, "x", small, f) == ImgErr::Io);
    CHECK(s.items().size() == 1 && fs.files.size() == 2);
  }
  // loi close (flush cuoi): Io, khong them muc, don file tam
  {
    MemFs fs; ImgStore s; s.begin(fs);
    int f = -1, a;
    CHECK(upload(s, "cu", small, a) == ImgErr::Ok);
    const std::string idx = fs.files["index.json"];
    fs.failClose = true;
    CHECK(upload(s, "x", small, f) == ImgErr::Io);
    fs.failClose = false;
    CHECK(s.items().size() == 1 && !fs.exists(".tmp") && !fs.exists("index.json.tmp") && fs.files["index.json"] == idx && fs.files.size() == 2);
  }
  // index.json.tmp ghi ngan/loi: khong doi ten de len index tot
  {
    MemFs fs; ImgStore s; s.begin(fs);
    int a, f;
    CHECK(upload(s, "cu", small, a) == ImgErr::Ok);
    const std::string idx = fs.files["index.json"];
    fs.failWriteAfter = fs.written + (long)small.size() + 10;  // du cho .tmp, khong du cho index
    CHECK(upload(s, "x", small, f) == ImgErr::Io);
    CHECK(fs.files["index.json"] == idx && !fs.exists("index.json.tmp"));
    fs.failWriteAfter = -1;
    CHECK(s.del(a) == ImgErr::Ok);
    ImgStore s2; s2.begin(fs); CHECK(s2.items().empty());
  }
  // ten qua cleanText: luu dang da loc; tu choi neu rong; NFD -> NFC
  {
    MemFs fs; ImgStore s; s.begin(fs);
    CHECK(s.start("\xF0\x9F\x98\x80", 100, 0, T) == ImgErr::BadName);            // chi co emoji: rong sau khi loc
    CHECK(s.start("\xE2\x80\xAE" "ab", 100, 0, T) == ImgErr::Ok);                // bidi bi bo
    int f; s.abort();
    Bytes b = small;
    CHECK(upload(s, "  me\xCC\x80o  x\xF0\x9F\x98\x80", b, f) == ImgErr::Ok);  // NFD "me" + huyen, emoji
    CHECK(s.items().back().name == "m\xC3\xA8o x");
  }
  // day: del van thanh cong khi khong ghi noi index tam
  {
    MemFs fs; ImgStore s; s.begin(fs);
    int a, b;
    CHECK(upload(s, "a", small, a) == ImgErr::Ok && upload(s, "b", anim, b) == ImgErr::Ok);
    fs.cap = fs.used();  // day tuyet doi
    CHECK(s.del(a) == ImgErr::Ok);
    CHECK(s.items().size() == 1 && s.items()[0].file == b && !fs.exists(std::to_string(a) + ".rv"));
    ImgStore s2; s2.begin(fs); CHECK(s2.items().size() == 1 && s2.items()[0].file == b);
  }
  // mat dien giua rename va ghi index: N.rv mo coi, index cu -> begin() don
  {
    MemFs fs; ImgStore s; s.begin(fs);
    int a, b;
    CHECK(upload(s, "a", small, a) == ImgErr::Ok);
    const std::string idxOld = fs.files["index.json"];
    CHECK(upload(s, "b", anim, b) == ImgErr::Ok);
    fs.files["index.json"] = idxOld;  // nhu chua kip ghi index moi
    ImgStore s2; CHECK(s2.begin(fs));
    CHECK(s2.items().size() == 1 && s2.items()[0].file == a && !fs.exists(std::to_string(b) + ".rv"));
    int c; CHECK(upload(s2, "c", small, c) == ImgErr::Ok && c != a);
  }
  // mat dien giua ghi index (del) va remove file: file mo coi -> don
  {
    MemFs fs; ImgStore s; s.begin(fs);
    int a, b;
    upload(s, "a", small, a); upload(s, "b", anim, b);
    const std::string copy = fs.files[std::to_string(a) + ".rv"];
    CHECK(s.del(a) == ImgErr::Ok);
    fs.files[std::to_string(a) + ".rv"] = copy;  // remove chua kip chay
    ImgStore s2; CHECK(s2.begin(fs));
    CHECK(s2.items().size() == 1 && s2.items()[0].file == b && !fs.exists(std::to_string(a) + ".rv"));
  }
  // ten
  {
    MemFs fs; ImgStore s; s.begin(fs);
    std::string n40, n41;
    for (int i = 0; i < 40; ++i) n40 += "a";
    n41 = n40 + "a";
    CHECK(s.start(n41, 100, 0, T) == ImgErr::BadName);
    CHECK(s.start(n40, 100, 0, T) == ImgErr::Ok);
    std::string v40;  // 40 ky tu co dau: nhieu hon 40 byte van duoc
    for (int i = 0; i < 40; ++i) v40 += "ệ";
    CHECK(s.start(v40, 100, 0, T) == ImgErr::Ok);
    CHECK(s.start(v40 + "ệ", 100, 0, T) == ImgErr::BadName);
    CHECK(s.start(std::string("a\nb"), 100, 0, T) == ImgErr::BadName);
    CHECK(s.start(std::string("a\x01" "b"), 100, 0, T) == ImgErr::BadName);
    CHECK(s.start(std::string("a\x7f"), 100, 0, T) == ImgErr::BadName);
    CHECK(s.start(std::string(""), 100, 0, T) == ImgErr::BadName);
    CHECK(s.start(std::string("a\xff" "b"), 100, 0, T) == ImgErr::BadName);  // UTF-8 hong
    CHECK(s.start(std::string("a\"b\\c"), 100, 0, T) == ImgErr::Ok);        // JSON thoat dung
  }
  // 32 anh toi da
  {
    MemFs fs; ImgStore s; s.begin(fs);
    int f;
    for (int i = 0; i < 32; ++i) CHECK(upload(s, "i" + std::to_string(i), small, f) == ImgErr::Ok);
    CHECK(s.items().size() == 32);
    CHECK(s.start("33", 100, 0, T) == ImgErr::Full);
    CHECK(!fs.exists(".tmp"));
    CHECK(s.del(s.items()[0].file) == ImgErr::Ok && s.items().size() == 31);
    CHECK(upload(s, "33", small, f) == ImgErr::Ok);
  }
  // order, del
  {
    MemFs fs; ImgStore s; s.begin(fs);
    int a, b, c;
    upload(s, "A", small, a); upload(s, "B", anim, b); upload(s, "C", big, c);
    CHECK(s.order({c, a}) == ImgErr::Order);
    CHECK(s.order({c, a, a}) == ImgErr::Order);
    CHECK(s.order({c, a, 99}) == ImgErr::Order);
    CHECK(s.order({c, a, b, b}) == ImgErr::Order);
    CHECK(s.items()[0].file == a);
    CHECK(s.order({c, a, b}) == ImgErr::Ok);
    CHECK(s.items()[0].file == c && s.items()[1].file == a && s.items()[2].file == b);
    // khoi dong lai giu thu tu va ten
    { ImgStore s2; CHECK(s2.begin(fs)); CHECK(s2.items().size() == 3 && s2.items()[0].file == c && s2.items()[0].name == "C" &&
        s2.items()[1].name == "A" && s2.items()[2].file == b && s2.items()[2].frames == 3); }
    CHECK(s.del(99) == ImgErr::NoFile);
    RvSrc* r; CHECK(s.openReader(a, r));
    CHECK(s.del(a) == ImgErr::Ok && !fs.exists(std::to_string(a) + ".rv") && s.items().size() == 2);
    { ImgStore s2; s2.begin(fs); CHECK(s2.items().size() == 2 && s2.items()[0].file == c && s2.items()[1].file == b); }
    // file moi khong dung lai so cua file da xoa trong lan chay nay
    int d; upload(s, "D", small, d); CHECK(d != a && d != b && d != c);
  }
  // index hong -> dung lai tu file .rv hop le
  {
    MemFs fs; { ImgStore s; s.begin(fs); int f; upload(s, "A", small, f); upload(s, "B", anim, f); }
    fs.files["index.json"] = "{khong phai json";
    fs.files["77.rv"] = "rac";  // file .rv khong hop le: bi xoa
    ImgStore s; CHECK(s.begin(fs));
    CHECK(s.items().size() == 2 && s.items()[0].name.empty() && s.items()[1].name.empty());
    CHECK(s.items()[0].frames == 1 && s.items()[1].frames == 3 && s.items()[0].file < s.items()[1].file);
    CHECK(!fs.exists("77.rv"));
    CHECK(s.items()[1].size == anim.size());
    { ImgStore s2; s2.begin(fs); CHECK(s2.items().size() == 2); }  // index da ghi lai
    // khong co index.json
    fs.remove("index.json");
    ImgStore s3; CHECK(s3.begin(fs) && s3.items().size() == 2);
  }
  // fs chua gan (begin that bai)
  {
    ImgStore s; CHECK(s.start("a", 10, 0, T) == ImgErr::NoFs);
  }

  if (g_fail) { std::printf("test_imgstore: %d / %d THAT BAI\n", g_fail, g_checks); return 1; }
  std::printf("test_imgstore: %d kiem tra DAT\n", g_checks);
  return 0;
}
