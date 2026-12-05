// Test KeyDecoder (Task 6): chong doi, giu OK thanh Back, nhieu nut cung luc.
#include <cstdio>
#include <string>
#include <vector>
#include "keys.h"

static int g_checks = 0, g_fail = 0;
#define CHECK(c)                                                       \
  do {                                                                 \
    ++g_checks;                                                        \
    if (!(c)) { std::printf("FAIL dong %d: %s\n", __LINE__, #c); ++g_fail; } \
  } while (0)

static char name(Key k) { return k == Key::Up ? 'U' : k == Key::Ok ? 'O' : k == Key::Down ? 'D' : 'B'; }

// Chay tu t0 toi t1 (moi 1 ms, gom het su kien moi lan) voi trang thai nut co dinh.
struct Sim {
  KeyDecoder d;
  uint32_t t = 1000;
  std::string ev;
  void hold(uint8_t raw, uint32_t ms) {
    for (uint32_t i = 0; i < ms; ++i, ++t) {
      Key k;
      while (d.update(raw, t, k)) ev += name(k);
    }
  }
};

int main() {
  { Sim s; s.hold(0, 100); CHECK(s.ev.empty()); }
  // bam nha tren / duoi
  { Sim s; s.hold(kBtnUp, 80); CHECK(s.ev == "U"); s.hold(0, 80); CHECK(s.ev == "U"); }
  { Sim s; s.hold(kBtnDown, 80); s.hold(0, 80); s.hold(kBtnDown, 80); s.hold(0, 80); CHECK(s.ev == "DD"); }
  // nhieu doi: bat/tat moi 5 ms trong 100 ms (chua on dinh du 30 ms) khong ra gi, sau do on dinh moi ra
  {
    Sim s;
    for (int i = 0; i < 10; ++i) { s.hold(kBtnUp, 5); s.hold(0, 5); }
    CHECK(s.ev.empty());
    s.hold(kBtnUp, 40); CHECK(s.ev == "U");
    for (int i = 0; i < 10; ++i) { s.hold(0, 5); s.hold(kBtnUp, 5); }  // doi khi nha
    s.hold(0, 40); s.hold(kBtnUp, 40); CHECK(s.ev == "UU");
  }
  // bam qua ngan (< 30 ms) khong tinh
  { Sim s; s.hold(kBtnOk, 20); s.hold(0, 100); CHECK(s.ev.empty()); }
  // OK ngan: ra O luc nha
  { Sim s; s.hold(kBtnOk, 200); CHECK(s.ev.empty()); s.hold(0, 60); CHECK(s.ev == "O"); }
  // giu OK: ra B dung mot lan, luc giu chu khong doi nha; nha khong ra O
  {
    Sim s; s.hold(kBtnOk, 640); CHECK(s.ev == "B");
    s.hold(kBtnOk, 3000); CHECK(s.ev == "B");
    s.hold(0, 60); CHECK(s.ev == "B");
    s.hold(kBtnOk, 100); s.hold(0, 60); CHECK(s.ev == "BO");  // lan bam sau binh thuong
  }
  // nguong giu: 30 ms chong doi + 600 ms -> B sau khoang 630 ms; 590 ms giu thi van la O
  { Sim s; s.hold(kBtnOk, 590); s.hold(0, 60); CHECK(s.ev == "O"); }
  // nhieu nut cung luc: ca hai deu ra, khong ket
  {
    Sim s; s.hold(kBtnUp | kBtnDown, 60); CHECK(s.ev == "UD");
    s.hold(0, 60); s.hold(kBtnUp, 60); s.hold(0, 60); CHECK(s.ev == "UDU");
  }
  // giu OK roi bam tren: B van ra, tren van ra, nha het khong ra O
  {
    Sim s; s.hold(kBtnOk, 100); s.hold(kBtnOk | kBtnUp, 700); s.hold(0, 60);
    CHECK(s.ev == "UB");
  }
  // millis tran 32 bit giua luc giu
  {
    Sim s; s.t = 0xFFFFFF00u; s.hold(kBtnOk, 700); CHECK(s.ev == "B"); s.hold(0, 60); CHECK(s.ev == "B");
  }
  if (g_fail) { std::printf("test_keys: %d / %d THAT BAI\n", g_fail, g_checks); return 1; }
  std::printf("test_keys: %d kiem tra DAT\n", g_checks);
  return 0;
}
