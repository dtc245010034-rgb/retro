// Test bo giai nen RV1 (Task 16). File mau sinh bang pc_app/retro/rv.py (tests/host/data/rv).
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include "rv.h"

static int g_checks = 0, g_fail = 0;
#define CHECK(c)                                                       \
  do {                                                                 \
    ++g_checks;                                                        \
    if (!(c)) { std::printf("FAIL dong %d: %s\n", __LINE__, #c); ++g_fail; } \
  } while (0)

typedef std::vector<uint8_t> Bytes;
static const size_t kPx = 160 * 128;

static Bytes load(const std::string& name) {
  std::ifstream f("tests/host/data/rv/" + name, std::ios::binary);
  return Bytes(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

struct MemSrc : RvSrc {
  const Bytes& d;
  size_t pos = 0;
  explicit MemSrc(const Bytes& b) : d(b) {}
  size_t read(uint8_t* b, size_t n) override {
    size_t k = d.size() - pos < n ? d.size() - pos : n;
    std::memcpy(b, d.data() + pos, k);
    pos += k;
    return k;
  }
  bool rewind() override { pos = 0; return true; }
  size_t size() override { return d.size(); }
};

// Giai het file: tra ve true neu open + moi next deu thanh cong. Kiem vung canh khong bi ghi.
static bool decodeAll(const Bytes& b, std::vector<uint16_t>* out = nullptr, uint16_t* frames = nullptr, bool* guardOk = nullptr) {
  MemSrc s(b);
  RvReader r;
  std::vector<uint16_t> buf(kPx + 64, 0xBEEF);
  if (guardOk) *guardOk = true;
  bool ok = r.open(s);
  if (frames) *frames = ok ? r.frames() : 0;
  if (ok) {
    for (uint16_t i = 0; i < r.frames() && ok; ++i) {
      uint16_t delay = 0;
      ok = r.next(buf.data(), delay);
      if (ok && out) out->insert(out->end(), buf.begin(), buf.begin() + kPx);
    }
  }
  if (guardOk)
    for (size_t i = kPx; i < kPx + 64; ++i) if (buf[i] != 0xBEEF) *guardOk = false;
  return ok;
}

static bool validate(const Bytes& b) {
  MemSrc s(b);
  uint16_t f = 0;
  return rvValidate(s, f);
}

// Dung file RV1 tu tay: mot khung, cac lenh cho truoc.
static void put16(Bytes& b, unsigned v) { b.push_back(v & 255); b.push_back(v >> 8); }
static void put32(Bytes& b, uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back((v >> (8 * i)) & 255); }
static Bytes header(unsigned w = 160, unsigned h = 128, unsigned n = 1, unsigned flags = 0) {
  Bytes b = {'R', 'V', '1', 0};
  put16(b, w); put16(b, h); put16(b, n); put16(b, flags);
  return b;
}
static Bytes oneFrame(const Bytes& cmds, unsigned lenDelta = 0) {
  Bytes b = header();
  put16(b, 0);
  put32(b, (uint32_t)cmds.size() + lenDelta);
  b.insert(b.end(), cmds.begin(), cmds.end());
  return b;
}
// n diem lap mot mau, dung nhieu lenh 0x40..0x7F
static void runCmds(Bytes& c, size_t n, unsigned v) {
  while (n) {
    size_t k = n > 64 ? 64 : n;
    c.push_back(0x40 | (k - 1));
    put16(c, v);
    n -= k;
  }
}

static void badCase(const char* name, const Bytes& b) {
  bool guard = true;
  bool a = decodeAll(b, nullptr, nullptr, &guard);
  bool v = validate(b);
  if (a || v || !guard) std::printf("ca sai: %s open+next=%d validate=%d guard=%d\n", name, a, v, guard);
  CHECK(!a);
  CHECK(!v);
  CHECK(guard);
}

int main() {
  const char* names[] = {"still", "anim3", "noise", "solid"};
  const unsigned nframes[] = {1, 3, 1, 1};
  for (int k = 0; k < 4; ++k) {
    Bytes rvb = load(std::string(names[k]) + ".rv"), ex = load(std::string(names[k]) + ".expect");
    CHECK(!rvb.empty());
    CHECK(ex.size() == nframes[k] * kPx * 2);
    std::vector<uint16_t> out;
    uint16_t fr = 0;
    bool guard = false;
    CHECK(decodeAll(rvb, &out, &fr, &guard));
    CHECK(guard);
    CHECK(fr == nframes[k]);
    CHECK(out.size() * 2 == ex.size() && std::memcmp(out.data(), ex.data(), ex.size()) == 0);
    uint16_t vf = 0;
    MemSrc s(rvb);
    CHECK(rvValidate(s, vf) && vf == nframes[k]);
  }

  // delay + quay ve khung dau (khung dau ve len nen den)
  {
    Bytes rvb = load("anim3.rv"), ex = load("anim3.expect");
    MemSrc s(rvb);
    RvReader r;
    CHECK(r.open(s));
    std::vector<uint16_t> buf(kPx);
    uint16_t d = 0;
    const uint16_t want[] = {100, 100, 250, 100};
    for (int i = 0; i < 4; ++i) {
      CHECK(r.next(buf.data(), d));
      CHECK(d == want[i]);
      size_t fi = i % 3;
      CHECK(std::memcmp(buf.data(), ex.data() + fi * kPx * 2, kPx * 2) == 0);
    }
  }

  // cat cut o moi vi tri
  {
    Bytes full = load("anim3.rv");
    for (size_t n = 0; n < full.size(); ++n) {
      Bytes t(full.begin(), full.begin() + n);
      if (decodeAll(t) || validate(t)) { std::printf("cat cut %zu van hop le\n", n); CHECK(false); break; }
      bool g = true;
      decodeAll(t, nullptr, nullptr, &g);
      if (!g) { CHECK(false); break; }
    }
    CHECK(true);
  }

  // loi dinh: sau khi next() tra false thi next() tiep van false, du nguon doc duoc lai binh thuong
  {
    struct Flaky : MemSrc {
      bool drop = false;
      explicit Flaky(const Bytes& b) : MemSrc(b) {}
      size_t read(uint8_t* b, size_t n) override {
        if (drop) return 0;
        return MemSrc::read(b, n);
      }
    };
    Bytes full = load("anim3.rv");
    Flaky s(full);
    RvReader r;
    CHECK(r.open(s));
    std::vector<uint16_t> buf(kPx);
    uint16_t d = 0;
    CHECK(r.next(buf.data(), d));
    s.drop = true;  // nguon het doc duoc: vai khung dem tu bo dem, roi that bai
    int n = 0;
    while (n < 10 && r.next(buf.data(), d)) ++n;
    CHECK(n < 10);
    s.drop = false;  // nguon doc lai duoc, nhung reader van phai bao loi
    for (int i = 0; i < 5; ++i) CHECK(!r.next(buf.data(), d));
    CHECK(r.open(s));  // mo lai thi het loi
    CHECK(r.next(buf.data(), d) && r.next(buf.data(), d) && r.next(buf.data(), d) && r.next(buf.data(), d));
  }
  // len lon hon ca file khong tran so (pos_ <= total_)
  { Bytes b = oneFrame(Bytes()); b[12] = b[13] = b[14] = b[15] = 0xFF; badCase("len 0xFFFFFFFF", b); }

  Bytes good;
  runCmds(good, kPx, 0x1234);
  CHECK(decodeAll(oneFrame(good)));
  CHECK(validate(oneFrame(good)));

  { Bytes b = oneFrame(good); b[0] = 'X'; badCase("magic sai", b); }
  { Bytes b = oneFrame(good); b[4] = 161; badCase("rong 161", b); }
  { Bytes b = oneFrame(good); b[6] = 127; badCase("cao 127", b); }
  { Bytes b = oneFrame(good); b[8] = 0; b[9] = 0; badCase("0 khung", b); }
  { Bytes b = oneFrame(good); b[8] = 121; badCase("121 khung", b); }
  { Bytes b = oneFrame(good); b[10] = 1; badCase("co khac 0", b); }
  badCase("len lon hon phan con lai", oneFrame(good, 1));
  badCase("len nho hon (thua lenh)", oneFrame(good, (unsigned)-1));
  { Bytes c; runCmds(c, kPx + 1, 7); badCase("phu 20481", oneFrame(c)); }
  { Bytes c; runCmds(c, kPx - 1, 7); badCase("phu 20479", oneFrame(c)); }
  { Bytes b = oneFrame(good); b.push_back(0); badCase("thua 1 byte cuoi file", b); }
  { Bytes c; c.push_back(0x3F); c.push_back(0x80); badCase("literal cut giua lenh", oneFrame(c)); }
  // 2 khung: khung 2 sai delay (nhieu khung ma delay 0)
  {
    Bytes b = header(160, 128, 2);
    for (int i = 0; i < 2; ++i) { put16(b, 0); put32(b, (uint32_t)good.size()); b.insert(b.end(), good.begin(), good.end()); }
    badCase("nhieu khung delay 0", b);
  }
  // lenh skip + literal hop le: 20479 skip + 1 literal
  {
    Bytes c;
    size_t n = kPx - 1;
    while (n) { size_t k = n > 64 ? 64 : n; c.push_back(k - 1); n -= k; }
    c.push_back(0x80); put16(c, 0xFFFF);
    std::vector<uint16_t> out;
    CHECK(decodeAll(oneFrame(c), &out));
    CHECK(out.size() == kPx && out[kPx - 1] == 0xFFFF && out[0] == 0);
  }

  if (g_fail) { std::printf("%d / %d kiem tra HONG\n", g_fail, g_checks); return 1; }
  std::printf("test_rv: %d kiem tra dat\n", g_checks);
  return 0;
}
