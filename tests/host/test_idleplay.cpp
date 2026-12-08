// Test man cho phat anh (Task 18): IdlePlayer + ImgStore tren MemFs, dong ho gia.
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include "idleplay.h"
#include "imgstore.h"
#include "memfs.h"

static int g_checks = 0, g_fail = 0;
#define CHECK(c)                                                       \
  do {                                                                 \
    ++g_checks;                                                        \
    if (!(c)) { std::printf("FAIL dong %d: %s\n", __LINE__, #c); ++g_fail; } \
  } while (0)

typedef std::vector<uint8_t> Bytes;
static void put16(Bytes& b, unsigned v) { b.push_back(v & 255); b.push_back(v >> 8); }
static void put32(Bytes& b, uint32_t v) { put16(b, v & 0xFFFF); put16(b, v >> 16); }

// File RV1: moi khung phu mot mau (colors[i]) bang 320 lenh lap 64 diem. delays[i] la delay (0 cho anh tinh).
static Bytes makeRv(const std::vector<unsigned>& delays, unsigned baseColor) {
  Bytes b = {'R', 'V', '1', 0};
  put16(b, 160); put16(b, 128); put16(b, (unsigned)delays.size()); put16(b, 0);
  for (size_t i = 0; i < delays.size(); ++i) {
    put16(b, delays[i]);
    put32(b, 320 * 3);
    for (int k = 0; k < 320; ++k) { b.push_back(0x40 | 63); put16(b, baseColor + (unsigned)i); }
  }
  return b;
}

static uint32_t T = 0;
static int g_allocs = 0, g_frees = 0;
static void* cAlloc(size_t n) { ++g_allocs; return std::malloc(n); }
static void cFree(void* p) { ++g_frees; std::free(p); }
static void* failAlloc(size_t) { return nullptr; }

static int add(ImgStore& s, const char* name, const Bytes& b) {
  uint32_t have = 0; int f = -1;
  if (s.start(name, (uint32_t)b.size(), crc32Update(0, b.data(), b.size()), T) != ImgErr::Ok) return -1;
  for (size_t o = 0; o < b.size(); o += 1024) {
    size_t n = b.size() - o < 1024 ? b.size() - o : 1024;
    if (s.chunk((uint32_t)o, b.data() + o, n, T, have) != ImgErr::Ok) return -1;
  }
  return s.finish(f) == ImgErr::Ok ? f : -1;
}

// Chay dong ho gia tu T den khi file() doi khac `from`; tra thoi diem (ms ke tu `t0`), -1 neu qua limit.
static long runUntilChange(IdlePlayer& p, int from, uint32_t t0, uint32_t limit, uint32_t step = 10) {
  for (uint32_t t = t0; t - t0 <= limit; t += step) {
    p.tick(t);
    if (p.file() != from) return (long)(t - t0);
  }
  return -1;
}

int main() {
  const Bytes still = makeRv({0}, 0x1000), anim = makeRv({100, 100, 100}, 0x2000);

  // anh tinh doi sau dung 10 s
  {
    MemFs fs; ImgStore s; s.begin(fs);
    int a = add(s, "a", still), b = add(s, "b", still);
    IdlePlayer p; p.enter(s, 0);
    CHECK(p.active() && p.file() == a && p.pixels() && p.pixels()[0] == 0x1000 && p.pixels()[20479] == 0x1000);
    CHECK(!p.tick(9990) && p.file() == a);
    CHECK(p.tick(10000) && p.file() == b);   // dung 10 s
    CHECK(!p.tick(19999) && p.file() == b);
    CHECK(p.tick(20000) && p.file() == a);   // het danh sach: ve dau
  }
  // anh dong 3 khung x 100 ms: doi o cuoi vong dau tien sau >= 10 s
  {
    MemFs fs; ImgStore s; s.begin(fs);
    int a = add(s, "a", anim), b = add(s, "b", still);
    IdlePlayer p; p.enter(s, 0);
    CHECK(p.file() == a && p.pixels()[0] == 0x2000);
    int frames = 0;
    long t = -1;
    for (uint32_t now = 10; now <= 12000; now += 10) {
      const bool nf = p.tick(now);
      if (p.file() != a) { t = (long)now; break; }
      if (nf) ++frames;
    }
    CHECK(t >= 10000 && t <= 10210);   // vong dai 300 ms: 34 vong = 10200 ms
    CHECK(p.file() == b);
    CHECK(frames >= 95 && frames <= 105);   // ~100 khung/10 s
    // khung doi dung thu tu tren man
    MemFs fs2; ImgStore s2; s2.begin(fs2); add(s2, "a", anim);
    IdlePlayer q; q.enter(s2, 0);
    CHECK(q.pixels()[0] == 0x2000);
    CHECK(!q.tick(50) && q.pixels()[0] == 0x2000);
    CHECK(q.tick(100) && q.pixels()[0] == 0x2001);
    CHECK(q.tick(200) && q.pixels()[0] == 0x2002);
    CHECK(q.tick(300) && q.pixels()[0] == 0x2000);   // quay ve khung dau
  }
  // anh dong 25 s -> doi sau 25 s; 50 s -> cat o 30 s
  {
    MemFs fs; ImgStore s; s.begin(fs);
    int a = add(s, "a", makeRv({5000, 5000, 5000, 5000, 5000}, 0x3000));
    int b = add(s, "b", makeRv({10000, 10000, 10000, 10000, 10000}, 0x4000));
    int c = add(s, "c", still);
    IdlePlayer p; p.enter(s, 0);
    CHECK(p.file() == a);
    long t = runUntilChange(p, a, 10, 40000);   // t: ms tu moc 10
    CHECK(t >= 24980 && t <= 25010);
    CHECK(p.file() == b);
    const uint32_t bStart = 10 + (uint32_t)t;
    long u = runUntilChange(p, b, bStart + 10, 60000);
    CHECK(u >= 29980 - 10 && u <= 30010);  // cat o 30 s ke tu luc bat dau b
    CHECK(p.file() == c);
  }
  // file hong bi bo qua
  {
    MemFs fs; ImgStore s; s.begin(fs);
    int a = add(s, "a", still), b = add(s, "b", anim), c = add(s, "c", still);
    // hong file a tren flash (dung dau sau khi da qua kiem tra luc tai len)
    fs.files[std::to_string(a) + ".rv"][0] = 'X';
    IdlePlayer p; p.enter(s, 0);
    CHECK(p.active() && p.file() == b);   // bo qua a
    long t = runUntilChange(p, b, 10310, 3000);
    CHECK(p.file() == c && t >= 0);
    long u = runUntilChange(p, c, 10310 + (uint32_t)t + 10, 11000);
    CHECK(u >= 0 && p.file() == b);       // vong lai: van bo qua a
    // hong giua chung (cat cut khung 2)
    MemFs fs2; ImgStore s2; s2.begin(fs2);
    int x = add(s2, "x", anim), y = add(s2, "y", still);
    std::string& d = fs2.files[std::to_string(x) + ".rv"];
    d.resize(d.size() - 100);
    IdlePlayer q; q.enter(s2, 0);
    CHECK(q.file() == x);
    bool moved = false;
    for (uint32_t now = 100; now <= 400; now += 100) { q.tick(now); if (q.file() == y) moved = true; }
    CHECK(moved && q.active());
  }
  // moi file hong: khong active
  {
    MemFs fs; ImgStore s; s.begin(fs);
    int a = add(s, "a", still), b = add(s, "b", anim);
    fs.files[std::to_string(a) + ".rv"][1] = 'X';
    fs.files[std::to_string(b) + ".rv"][0] = 'X';
    g_allocs = g_frees = 0;
    IdlePlayer p(cAlloc, cFree); p.enter(s, 0);
    CHECK(!p.active() && p.file() == -1 && !p.tick(100));
    CHECK(s.readerFile() == 0);   // khong giu file
    p.leave();
    CHECK(g_allocs == 1 && g_frees == 1);
    // tick sau khi het anh
    MemFs fs2; ImgStore s2; s2.begin(fs2);
    int x = add(s2, "x", anim);
    fs2.files[std::to_string(x) + ".rv"].resize(100);
    IdlePlayer q; q.enter(s2, 0);
    CHECK(!q.active());
  }
  // khong co anh / khong gan duoc / khong cap duoc bo dem
  {
    ImgStore none; IdlePlayer p; p.enter(none, 0); CHECK(!p.active());
    MemFs fs; ImgStore s; s.begin(fs);
    p.enter(s, 0); CHECK(!p.active());
    add(s, "a", still);
    IdlePlayer q(failAlloc, cFree); q.enter(s, 0); CHECK(!q.active() && !q.tick(10) && q.pixels() == nullptr);
  }
  // leave tra bo dem (dem cap phat) va dong file; enter lai; xoa anh dang phat
  {
    MemFs fs; ImgStore s; s.begin(fs);
    int a = add(s, "a", still), b = add(s, "b", anim);
    g_allocs = g_frees = 0;
    IdlePlayer p(cAlloc, cFree);
    p.enter(s, 0);
    CHECK(g_allocs == 1 && g_frees == 0 && s.readerFile() == a);
    p.leave();
    CHECK(g_frees == 1 && s.readerFile() == 0 && !p.active() && p.pixels() == nullptr);
    p.leave(); CHECK(g_frees == 1);  // goi lai khong tra hai lan
    p.enter(s, 100);
    CHECK(p.file() == b);              // tiep tuc tu anh ke sau
    p.enter(s, 200);                   // enter hai lan: khong ro ri
    CHECK(g_allocs == 3 && g_frees == 2);
    p.leave();
    CHECK(g_allocs == g_frees);
    p.enter(s, 0);
    CHECK(p.file() == b);              // lan truoc dang phat a
    CHECK(s.del(b) == ImgErr::Ok);     // xoa dung anh dang phat
    CHECK(p.tick(10) && p.file() == a);
    CHECK(s.del(a) == ImgErr::Ok);
    CHECK(!p.tick(20) && !p.active());
    p.leave();
  }
  // mot anh duy nhat: choi lai sau 10 s, van active
  {
    MemFs fs; ImgStore s; s.begin(fs);
    int a = add(s, "a", still);
    IdlePlayer p; p.enter(s, 0);
    CHECK(p.tick(10000) && p.file() == a && p.active());
  }
  std::printf("test_idleplay: %d kiem tra, %d loi\n", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
