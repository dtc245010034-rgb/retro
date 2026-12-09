// Test sanitize/sameSettings (Task 6, buoc 1).
#include <cmath>
#include <cstdio>
#include "settings.h"

static int g_checks = 0, g_fail = 0;
#define CHECK(c)                                                       \
  do {                                                                 \
    ++g_checks;                                                        \
    if (!(c)) { std::printf("FAIL dong %d: %s\n", __LINE__, #c); ++g_fail; } \
  } while (0)

static Settings with(void (*f)(Settings&)) { Settings s; f(s); return sanitize(s); }

int main() {
  const Settings def;
  // mac dinh da hop le, sanitize khong doi gi
  CHECK(sameSettings(sanitize(def), def));
  // cac ca trong ke hoach
  CHECK(with([](Settings& s) { s.brightness = 0; }).brightness == 5);
  CHECK(with([](Settings& s) { s.theme = 9; }).theme == 0);
  CHECK(with([](Settings& s) { s.clock = 9; }).clock == 0);
  CHECK(with([](Settings& s) { s.tempOffset = 50; }).tempOffset == 0);
  CHECK(with([](Settings& s) { s.idleSec = 7; }).idleSec == 60);
  CHECK(with([](Settings& s) { s.idleClock = 7; }).idleClock == 0);
  CHECK(with([](Settings& s) { s.idleClock = 2; }).idleClock == 2);
  CHECK(with([](Settings& s) { s.idleClock = 5; }).idleClock == 5);
  CHECK(with([](Settings& s) { s.idleClock = 6; }).idleClock == 0);
  { Settings a, b; b.idleClock = 1; CHECK(!sameSettings(a, b)); }
  // bien
  CHECK(with([](Settings& s) { s.brightness = 4; }).brightness == 5);
  CHECK(with([](Settings& s) { s.brightness = 5; }).brightness == 5);
  CHECK(with([](Settings& s) { s.brightness = 255; }).brightness == 255);
  CHECK(with([](Settings& s) { s.theme = 2; }).theme == 2);
  CHECK(with([](Settings& s) { s.theme = 3; }).theme == 0);
  CHECK(with([](Settings& s) { s.clock = 1; }).clock == 1);
  CHECK(with([](Settings& s) { s.clock = 2; }).clock == 0);
  for (int v : {0, 30, 60, 300}) {
    Settings s; s.idleSec = (uint16_t)v; CHECK(sanitize(s).idleSec == v);
  }
  for (int v : {1, 29, 31, 59, 61, 120, 299, 301, 65535}) {
    Settings s; s.idleSec = (uint16_t)v; CHECK(sanitize(s).idleSec == 60);
  }
  CHECK(with([](Settings& s) { s.tempOffset = -10; }).tempOffset == -10);
  CHECK(with([](Settings& s) { s.tempOffset = 10; }).tempOffset == 10);
  CHECK(with([](Settings& s) { s.tempOffset = 10.01f; }).tempOffset == 0);
  CHECK(with([](Settings& s) { s.tempOffset = -10.5f; }).tempOffset == 0);
  CHECK(with([](Settings& s) { s.tempOffset = NAN; }).tempOffset == 0);
  CHECK(with([](Settings& s) { s.tempOffset = INFINITY; }).tempOffset == 0);
  CHECK(std::fabs(with([](Settings& s) { s.tempOffset = -1.26f; }).tempOffset - (-1.3f)) < 1e-4f);
  CHECK(std::fabs(with([](Settings& s) { s.tempOffset = 2.04f; }).tempOffset - 2.0f) < 1e-4f);
  // muc sai khong keo muc dung ve mac dinh
  {
    Settings s; s.brightness = 120; s.theme = 2; s.clock = 7; s.idleSec = 300; s.sound = false; s.tempOffset = 99;
    Settings r = sanitize(s);
    CHECK(r.brightness == 120 && r.theme == 2 && r.clock == 0 && r.idleSec == 300 && !r.sound && r.tempOffset == 0);
  }
  // sameSettings
  {
    Settings a, b; CHECK(sameSettings(a, b));
    b.sound = false; CHECK(!sameSettings(a, b));
    b = a; b.wifi = false; CHECK(!sameSettings(a, b));
    b = a; b.tempOffset = 0.04f; CHECK(sameSettings(a, b));  // cung 0,0 sau lam tron
    b.tempOffset = 0.1f; CHECK(!sameSettings(a, b));
  }
  // khu vuc thoi tiet
  {
    CHECK(def.lat == 21.03f && def.lon == 105.85f && def.city == "Hà Nội");
    CHECK(with([](Settings& s) { s.lat = 91; }).lat == def.lat);
    CHECK(with([](Settings& s) { s.lat = NAN; }).lat == def.lat);
    CHECK(with([](Settings& s) { s.lon = -181; }).lon == def.lon);
    CHECK(with([](Settings& s) { s.lon = INFINITY; }).lon == def.lon);
    CHECK(with([](Settings& s) { s.lat = -90; }).lat == -90.0f && with([](Settings& s) { s.lon = 180; }).lon == 180.0f);
    CHECK(with([](Settings& s) { s.city = ""; }).city == "Hà Nội");
    CHECK(with([](Settings& s) { s.city = "\xf0\x9f\x98\x80"; }).city == "Hà Nội");  // emoji bi bo -> rong -> mac dinh
    CHECK(with([](Settings& s) { s.city = std::string(40, 'a'); }).city.size() == 24);
    CHECK(with([](Settings& s) { s.city = "  Đà   Nẵng "; }).city == "Đà Nẵng");
    CHECK(with([](Settings& s) { s.lat = 10.123456f; }).lat == 10.1235f);
    Settings a, b; b.lat = 10; CHECK(!sameSettings(a, b));
    b = a; b.lon = 100; CHECK(!sameSettings(a, b));
    b = a; b.city = "Huế"; CHECK(!sameSettings(a, b));
  }
  if (g_fail) { std::printf("test_settings: %d / %d THAT BAI\n", g_fail, g_checks); return 1; }
  std::printf("test_settings: %d kiem tra DAT\n", g_checks);
  return 0;
}
