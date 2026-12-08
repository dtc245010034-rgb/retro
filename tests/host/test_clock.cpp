// Test gio (Task 8): doi epoch sang gio UTC+7, nhan nhan, noi suy giua hai lan dong bo, millis tran, cap nhat Env moi giay.
#include <cstdint>
#include <cstdio>
#include <string>
#include "clock.h"
#include "model.h"

static int g_checks = 0, g_fail = 0;
#define CHECK(c)                                                       \
  do {                                                                 \
    ++g_checks;                                                        \
    if (!(c)) { std::printf("FAIL dong %d: %s\n", __LINE__, #c); ++g_fail; } \
  } while (0)

int main() {
  // ---- doi gio: 1765126800 UTC = 0:00 thu Hai 8/12/2025 (UTC+7)
  {
    LocalTime t = toLocal(1765126800);
    CHECK(t.minutes == 0 && t.dow == 1 && t.day == 8 && t.month == 12 && t.year == 2025);
  }
  // ---- giao nam: 16:59:59 UTC 31/12/2025 = 23:59:59 cung ngay; 17:00:00 UTC = 0:00 1/1/2026
  {
    LocalTime a = toLocal(1767200399);
    CHECK(a.minutes == 23 * 60 + 59 && a.day == 31 && a.month == 12 && a.year == 2025);
    LocalTime b = toLocal(1767200400);
    CHECK(b.minutes == 0 && b.day == 1 && b.month == 1 && b.year == 2026);
  }
  // ---- nam nhuan: 0:00 29/2/2028 (1835370000), truoc do 28/2 23:59, sau do 1/3
  {
    LocalTime a = toLocal(1835370000);
    CHECK(a.minutes == 0 && a.day == 29 && a.month == 2 && a.year == 2028);
    LocalTime b = toLocal(1835370000 - 60);
    CHECK(b.minutes == 23 * 60 + 59 && b.day == 28 && b.month == 2);
    LocalTime c = toLocal(1835370000 + 86400);
    CHECK(c.minutes == 0 && c.day == 1 && c.month == 3 && c.year == 2028);
  }
  // ---- thu Nam 3/12/2026 (0:00 = 1796230800): nhan "T5 3/12"
  {
    LocalTime t = toLocal(1796230800);
    CHECK(t.dow == 4 && t.day == 3 && t.month == 12 && t.year == 2026);
    CHECK(dateLabel(t) == "T5 3/12");
  }
  // ---- Chu nhat 6/12/2026 (1796490000): dow 0, nhan "CN 6/12"; LocalTime truc tiep cho "CN 7/12"
  {
    LocalTime t = toLocal(1796490000);
    CHECK(t.dow == 0 && t.day == 6 && dateLabel(t) == "CN 6/12");
    LocalTime s{0, 0, 7, 12, 2026};
    CHECK(dateLabel(s) == "CN 7/12");
  }
  // ---- TimeSource: chua co nguon
  {
    TimeSource ts;
    CHECK(!ts.valid());
    CHECK(ts.epochAt(12345) == 0);
  }
  // ---- fromPc roi 1000 ms sau tang dung 1 s
  {
    TimeSource ts;
    ts.fromPc(1000, 500);
    CHECK(ts.valid());
    CHECK(ts.epochAt(500) == 1000);
    CHECK(ts.epochAt(1499) == 1000);
    CHECK(ts.epochAt(1500) == 1001);
    CHECK(ts.epochAt(499) == 999);  // truoc moc: lam tron xuong
  }
  // ---- fromNtp sau fromPc thi dung NTP (nguon moi nhat)
  {
    TimeSource ts;
    ts.fromPc(1000, 0);
    ts.fromNtp(5000, 2000);
    CHECK(ts.epochAt(2000) == 5000);
    CHECK(ts.epochAt(3000) == 5001);
    ts.fromPc(7000, 4000);
    CHECK(ts.epochAt(4000) == 7000);
  }
  // ---- millis tran qua 0: moc gan 0xFFFFFF00, 1000 ms sau la wrap, van tang dung 1 s
  {
    TimeSource ts;
    const uint32_t at = 0xFFFFFF00u;
    ts.fromPc(100, at);
    CHECK(ts.epochAt(at) == 100);
    CHECK(ts.epochAt(at + 1000) == 101);
    CHECK(ts.epochAt(at + 999) == 100);
    CHECK(ts.epochAt(at - 1) == 99);
  }
  // ---- Model: Env.minutes va Env.date cap nhat moi giay tu TimeSource; chua co nguon thi giu -1 / rong
  {
    Model m;
    m.tick(1000);
    CHECK(m.env.minutes == -1 && m.env.date.empty());
    m.timeSrc.fromPc(1796230800 + 9 * 3600 + 41 * 60, 1000);  // 9:41 thu Nam 3/12/2026
    m.tick(1000);
    CHECK(m.env.minutes == 9 * 60 + 41 && m.env.date == "T5 3/12");
    m.timeSrc.fromPc(1796230800 + 10 * 3600, 1000);  // doi nguon ngay trong cung giay: chua cap nhat Env
    m.tick(1999);
    CHECK(m.env.minutes == 9 * 60 + 41);
    m.tick(2000);
    CHECK(m.env.minutes == 10 * 60);
  }

  // ---- rebase: 30 ngay mo phong, moc tu 0xFFFFF000 (vuot qua mot lan millis tran), moi gio rebase
  {
    const int64_t base = 1796230800;
    const uint32_t at = 0xFFFFF000u;
    TimeSource ts, never;  // never: khong bao gio rebase, de chung minh loi neu thieu buoc nay
    ts.fromPc(base, at);
    never.fromPc(base, at);
    bool neverWrong = false;
    for (uint32_t h = 1; h <= 720; ++h) {
      const uint32_t now = at + h * 3600000u;  // uint32: tran qua 0
      ts.rebase(now);
      CHECK(ts.epochAt(now) == base + (int64_t)h * 3600);
      CHECK(ts.epochAt(now + 1234) == base + (int64_t)h * 3600 + 1);
      if (never.epochAt(now) != base + (int64_t)h * 3600) neverWrong = true;
    }
    CHECK(neverWrong);  // khong rebase thi sai sau 24,8 ngay (kiem tra test nay that su co y nghia)
    TimeSource none;
    none.rebase(12345);
    CHECK(!none.valid() && none.epochAt(12345) == 0);
    // Model: tick moi gio thi epoch van dung qua 30 ngay
    Model m;
    m.timeSrc.fromPc(base, at);
    for (uint32_t h = 1; h <= 720; ++h) {
      const uint32_t now = at + h * 3600000u;
      m.tick(now);
      CHECK(m.timeSrc.epochAt(now) == base + (int64_t)h * 3600);
    }
  }
  if (g_fail) { std::printf("test_clock: %d / %d THAT BAI\n", g_fail, g_checks); return 1; }
  std::printf("test_clock: %d kiem tra DAT\n", g_checks);
  return 0;
}
