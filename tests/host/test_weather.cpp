// Test thoi tiet (Task 9): bang WMO, URL, parse Open-Meteo (mau that trong tests/host/data), lich lay.
// Mau: openmeteo_hanoi.json (Ha Noi, ma 1), openmeteo_singapore_rain.json (Singapore, mua rao ma 80),
// openmeteo_jakarta_thunder.json (Jakarta, dong ma 95) deu lay that bang curl ngay 2026-12-08, khong sua tay.
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include "weather.h"

static int g_checks = 0, g_fail = 0;
#define CHECK(c)                                                       \
  do {                                                                 \
    ++g_checks;                                                        \
    if (!(c)) { std::printf("FAIL dong %d: %s\n", __LINE__, #c); ++g_fail; } \
  } while (0)

static std::string load(const char* name) {
  std::ifstream f(std::string("tests/host/data/") + name, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}
static bool parse(const std::string& j, Weather& w) { return parseOpenMeteo(j.data(), j.size(), w); }

static bool same(const Weather& a, const Weather& b) {
  if (a.valid != b.valid || a.city != b.city || a.desc != b.desc || a.updated != b.updated || a.icon != b.icon ||
      a.temp != b.temp || a.rain != b.rain || a.wind != b.wind) return false;
  for (int i = 0; i < 3; ++i)
    if (a.days[i].dow != b.days[i].dow || a.days[i].icon != b.days[i].icon || a.days[i].lo != b.days[i].lo || a.days[i].hi != b.days[i].hi) return false;
  return true;
}

int main() {
  // ---- wmo
  CHECK(wmo(0).icon == WxIcon::Sun && std::string(wmo(0).desc) == "Nắng");
  CHECK(wmo(1).icon == WxIcon::Sun && std::string(wmo(1).desc) == "Ít mây");
  CHECK(wmo(2).icon == WxIcon::Part && std::string(wmo(2).desc) == "Ít mây");
  CHECK(wmo(3).icon == WxIcon::Cloud && std::string(wmo(3).desc) == "Nhiều mây");
  CHECK(wmo(45).icon == WxIcon::Cloud && std::string(wmo(48).desc) == "Sương mù");
  CHECK(wmo(51).icon == WxIcon::Rain && std::string(wmo(55).desc) == "Mưa phùn");
  CHECK(wmo(61).icon == WxIcon::Rain && std::string(wmo(61).desc) == "Mưa");
  CHECK(wmo(65).icon == WxIcon::Rain && std::string(wmo(67).desc) == "Mưa");
  CHECK(wmo(80).icon == WxIcon::Rain && std::string(wmo(82).desc) == "Mưa rào");
  CHECK(wmo(95).icon == WxIcon::Rain && std::string(wmo(95).desc) == "Dông");
  CHECK(std::string(wmo(99).desc) == "Dông");
  CHECK(std::string(wmo(71).desc) == "Tuyết");
  CHECK(wmo(7).icon == WxIcon::Cloud && std::string(wmo(7).desc) == "Không rõ");
  CHECK(std::string(wmo(-1).desc) == "Không rõ" && std::string(wmo(1000).desc) == "Không rõ");

  // ---- URL
  {
    const std::string u = openMeteoUrl(21.03f, 105.85f);
    CHECK(u.find("https://api.open-meteo.com/v1/forecast?") == 0);
    CHECK(u.find("latitude=21.03&longitude=105.85") != std::string::npos);
    CHECK(u.find("current=temperature_2m,weather_code,wind_speed_10m,precipitation_probability") != std::string::npos);
    CHECK(u.find("&daily=weather_code,temperature_2m_max,temperature_2m_min&forecast_days=4&timezone=Asia%2FHo_Chi_Minh") != std::string::npos);
    CHECK(openMeteoUrl(-33.87f, -70.5f).find("latitude=-33.87&longitude=-70.50") != std::string::npos);
    CHECK(u.size() < 250);
  }

  // ---- mau that
  {
    Weather w;
    w.city = "Hà Nội"; w.updated = "09:30";
    CHECK(parse(load("openmeteo_hanoi.json"), w));
    CHECK(w.valid && w.temp == 30 && w.icon == WxIcon::Sun && w.desc == "Ít mây" && w.wind == 3 && w.rain == 0);  // 29,8 -> 30; 3,1 -> 3
    CHECK(w.city == "Hà Nội" && w.updated == "09:30");  // parse khong dung city/updated
    // 2026-12-08 la Thu Ba; ngay 1..3 la T4, T5, T6 (mã 51, 53, 51; max 29,2 / 20,6 / 20,5; min 20,7 / 17,6 / 17,4)
    CHECK(w.days[0].dow == "T4" && w.days[1].dow == "T5" && w.days[2].dow == "T6");
    CHECK(w.days[0].icon == WxIcon::Rain && w.days[0].hi == 29 && w.days[0].lo == 21);
    CHECK(w.days[1].hi == 21 && w.days[1].lo == 18 && w.days[2].hi == 21 && w.days[2].lo == 17);
  }
  {
    Weather w;
    CHECK(parse(load("openmeteo_singapore_rain.json"), w));
    CHECK(w.valid && w.temp == 29 && w.icon == WxIcon::Rain && w.desc == "Mưa rào" && w.rain == 83 && w.wind == 4);
    CHECK(w.days[0].icon == WxIcon::Rain && w.days[2].icon == WxIcon::Rain && w.days[2].hi == 32);
  }
  {
    Weather w;
    CHECK(parse(load("openmeteo_jakarta_thunder.json"), w));
    CHECK(w.valid && w.temp == 27 && w.icon == WxIcon::Rain && w.desc == "Dông" && w.rain == 96 && w.wind == 8);
  }
  // ---- thu trong tuan qua Chu nhat va doi thang/nam: tu sua tay mot mau that (chi doi daily.time)
  {
    std::string j = load("openmeteo_hanoi.json");
    const std::string from = "\"time\":[\"2026-12-08\",\"2026-12-09\",\"2026-12-10\",\"2026-12-11\"]";
    const std::string to = "\"time\":[\"2026-12-31\",\"2027-01-01\",\"2027-01-02\",\"2027-01-03\"]";  // T5 31/12 -> T6, T7, CN
    const size_t at = j.find(from);
    CHECK(at != std::string::npos);
    j.replace(at, from.size(), to);
    Weather w;
    CHECK(parse(j, w) && w.days[0].dow == "T6" && w.days[1].dow == "T7" && w.days[2].dow == "CN");
  }

  // ---- loi: out giu nguyen
  {
    Weather keep;
    keep.valid = true; keep.city = "Hà Nội"; keep.desc = "Mưa"; keep.updated = "09:30"; keep.icon = WxIcon::Rain;
    keep.temp = 24; keep.rain = 70; keep.wind = 9; keep.days[1].dow = "T5"; keep.days[1].hi = 25; keep.days[1].lo = 19;
    const std::string good = load("openmeteo_hanoi.json");
    // cat ngang o moi do dai (ke ca het vai ky tu cuoi): luon false va khong doi out
    int cutOk = 0;
    for (size_t n = 0; n < good.size(); ++n) {
      Weather w = keep;
      if (parse(good.substr(0, n), w)) ++cutOk;
      if (!same(w, keep)) { CHECK(false); break; }
    }
    CHECK(cutOk == 0);
    Weather w = keep;
    CHECK(!parse("", w) && same(w, keep));
    CHECK(!parseOpenMeteo(nullptr, 0, w) && same(w, keep));
    CHECK(!parse(R"({"error":true,"reason":"Latitude must be in range of -90 to 90 deg. Given: 91.0."})", w) && same(w, keep));
    CHECK(!parse("[1,2]", w) && same(w, keep));
    CHECK(!parse("<html>429</html>", w) && same(w, keep));
    // thieu daily
    std::string nod = good;
    const size_t d = nod.find(",\"daily_units\"");
    CHECK(d != std::string::npos);
    nod = nod.substr(0, d) + "}";
    CHECK(!parse(nod, w) && same(w, keep));
    // thieu current
    CHECK(!parse(R"({"daily":{"time":["2026-12-08","2026-12-09","2026-12-10","2026-12-11"],"weather_code":[1,1,1,1],"temperature_2m_max":[1,2,3,4],"temperature_2m_min":[0,1,2,3]}})", w) && same(w, keep));
    // thieu / null nhiet do hien tai, ma, gio
    for (const char* bad : {"\"temperature_2m\":29.8,", "\"weather_code\":1,", "\"wind_speed_10m\":3.1,"}) {
      std::string j = good;
      const size_t p = j.find(std::string(bad), j.find("\"current\":{"));
      CHECK(p != std::string::npos);
      j.erase(p, std::string(bad).size());
      CHECK(!parse(j, w) && same(w, keep));
    }
    {
      std::string j = good;
      const size_t p = j.find("\"temperature_2m\":29.8");
      j.replace(p, 21, "\"temperature_2m\":null");
      CHECK(!parse(j, w) && same(w, keep));
    }
    // null trong daily (ngay 1..3) -> false
    {
      std::string j = good;
      const size_t p = j.find("\"temperature_2m_max\":[30.3,29.2");
      CHECK(p != std::string::npos);
      j.replace(p, 31, "\"temperature_2m_max\":[30.3,null");
      CHECK(!parse(j, w) && same(w, keep));
    }
    // mang daily ngan (3 ngay)
    CHECK(!parse(R"({"current":{"temperature_2m":20,"weather_code":1,"wind_speed_10m":3,"precipitation_probability":0},"daily":{"time":["2026-12-08","2026-12-09","2026-12-10"],"weather_code":[1,1,1],"temperature_2m_max":[1,2,3],"temperature_2m_min":[0,1,2]}})", w) && same(w, keep));
    // ngay sai dinh dang
    {
      std::string j = good;
      const size_t p = j.find("2026-12-09");
      j.replace(p, 10, "09/12/2026");
      CHECK(!parse(j, w) && same(w, keep));
    }
    // nhiet do vo ly
    CHECK(!parse(R"({"current":{"temperature_2m":500,"weather_code":1,"wind_speed_10m":3},"daily":{"time":["2026-12-08","2026-12-09","2026-12-10","2026-12-11"],"weather_code":[1,1,1,1],"temperature_2m_max":[1,2,3,4],"temperature_2m_min":[0,1,2,3]}})", w) && same(w, keep));
    // xac suat mua null: chap nhan, coi la 0
    {
      std::string j = good;
      const size_t p = j.find("\"precipitation_probability\":0}");
      j.replace(p, 30, "\"precipitation_probability\":null}");
      CHECK(parse(j, w) && w.valid && w.rain == 0 && w.temp == 30);
    }
  }

  // ---- hhmm
  CHECK(hhmm(0) == "00:00" && hhmm(570) == "09:30" && hhmm(1439) == "23:59");
  CHECK(hhmm(-1).empty() && hhmm(1440).empty());

  // ---- lich lay
  {
    const uint32_t M = 60000;
    CHECK(WxSchedule::backoffMs(1) == 1 * M && WxSchedule::backoffMs(2) == 2 * M && WxSchedule::backoffMs(3) == 4 * M);
    CHECK(WxSchedule::backoffMs(4) == 8 * M && WxSchedule::backoffMs(5) == 15 * M && WxSchedule::backoffMs(50) == 15 * M);
    WxSchedule s;
    CHECK(s.due(0));                      // lan dau: lay ngay
    CHECK(s.due(5));                      // chua co ket qua: van den han
    s.onResult(true, 1000);
    CHECK(!s.due(1000) && !s.due(1000 + 15 * M - 1) && s.due(1000 + 15 * M));
    s.onResult(false, 2000);
    CHECK(s.fails() == 1 && !s.due(2000 + M - 1) && s.due(2000 + M));
    s.onResult(false, 70000); CHECK(!s.due(70000 + 2 * M - 1) && s.due(70000 + 2 * M));
    s.onResult(false, 0); CHECK(!s.due(4 * M - 1) && s.due(4 * M));
    s.onResult(false, 0); CHECK(!s.due(8 * M - 1) && s.due(8 * M));
    s.onResult(false, 0); CHECK(s.fails() == 5 && !s.due(15 * M - 1) && s.due(15 * M));
    s.onResult(false, 0); CHECK(s.fails() == 6 && !s.due(15 * M - 1) && s.due(15 * M));
    s.onResult(true, 100); CHECK(s.fails() == 0 && !s.due(100 + 15 * M - 1));
    // doi khu vuc: lay lai ngay va dem loi ve 0
    s.onResult(false, 100); s.requestNow(); CHECK(s.due(101) && s.fails() == 0);
    // chot den han: sau khi den han thi khong "het han" lai du millis troi qua 24,8 ngay
    WxSchedule t;
    t.onResult(true, 0);
    CHECK(t.due(15 * M));
    CHECK(t.due(0x90000000u));  // da chot
    // millis tran qua 0
    WxSchedule u;
    u.onResult(true, 0xFFFFFFFFu - 1000);
    CHECK(!u.due(0xFFFFFFFFu) && !u.due(5 * M) && u.due(0xFFFFFFFFu - 1000 + 15 * M));
  }

  // ---- WxFlow: khu vuc, ma yeu cau, han chot, ket qua tre/cu
  {
    const uint32_t M = 60000;
    WxFlow f;
    f.setRegion(21.03f, 105.85f);
    CHECK(f.shouldSend(0, true) && !f.shouldSend(0, false));  // lan dau: gui ngay khi duoc phep
    const uint32_t id1 = f.nextId();
    CHECK(f.sent(1000) == id1 && f.inflight() && !f.shouldSend(1001, true));
    CHECK(!f.accept(id1 + 7));                                 // ma la: bo, van dang bay
    CHECK(f.inflight());
    CHECK(f.accept(id1)); f.finish(true, 2000);
    { WxFlow cp = f; CHECK(!f.inflight() && !cp.shouldSend(2000 + 15 * M - 1, true) && cp.shouldSend(2000 + 15 * M, true)); }
    // doi ten thanh pho khong anh huong (WxFlow chi thay toa do); doi toa do < 0,005 do cung khong
    CHECK(!f.setRegion(21.0304f, 105.8504f));                 // cung khu vuc: khong bao doi
    CHECK(!f.shouldSend(3000, true));
    // doi khu vuc khi dang bay: ket qua cu bi bo, lay lai ngay voi ma moi
    CHECK(f.setRegion(10.78f, 106.7f) && !f.setRegion(10.78f, 106.7f));  // doi: bao mot lan
    CHECK(f.shouldSend(4000, true));
    const uint32_t id2 = f.nextId(); CHECK(f.sent(4000) == id2 && id2 > id1);
    f.setRegion(21.03f, 105.85f);
    CHECK(!f.accept(id2) && !f.inflight());                   // bo ket qua cu
    CHECK(f.shouldSend(4001, true));
    const uint32_t id3 = f.nextId(); f.sent(4001);
    CHECK(f.accept(id3)); f.finish(false, 4100);              // loi that: lui 1 phut
    CHECK(!f.shouldSend(4100 + M - 1, true) && f.shouldSend(4100 + M, true));
    // het han 60 s: tinh la loi, lui lich; ket qua ve tre (ma cu) bi bo
    const uint32_t id4 = f.nextId(); f.sent(10000);
    CHECK(!f.timedOut(10000 + WxFlow::kDeadlineMs - 1) && f.inflight());
    CHECK(f.timedOut(10000 + WxFlow::kDeadlineMs) && !f.inflight() && f.sched.fails() == 2);
    CHECK(!f.timedOut(10000 + WxFlow::kDeadlineMs + 5));       // chi bao mot lan
    CHECK(!f.accept(id4));                                     // tre: bo
    CHECK(!f.shouldSend(70000 + 2 * M - 1, true) && f.shouldSend(70000 + 2 * M, true));
    // gui lai: ket qua tre cua id4 khong duoc nhan nham thanh ket qua cua id5
    const uint32_t id5 = f.nextId(); f.sent(300000);
    CHECK(id5 != id4 && !f.accept(id4) && f.inflight() && f.accept(id5));
    // het han khi da doi khu vuc: khong tinh la loi, lay lai ngay
    f.finish(true, 300001);
    f.setRegion(1.0f, 1.0f); f.nextId(); f.sent(400000); f.setRegion(2.0f, 2.0f);
    CHECK(f.timedOut(400000 + WxFlow::kDeadlineMs) && f.sched.fails() == 0 && f.shouldSend(460001, true));
    // millis tran qua 0 khi dang bay
    WxFlow k; CHECK(!k.setRegion(1, 1));                      // lan dau khong phai la doi khu vuc
    WxFlow g; g.setRegion(1, 1); g.sent(0xFFFFFFFFu - 1000);
    CHECK(!g.timedOut(5000) && g.timedOut(0xFFFFFFFFu - 1000 + WxFlow::kDeadlineMs));
  }
  if (g_fail) { std::printf("test_weather: %d / %d THAT BAI\n", g_fail, g_checks); return 1; }
  std::printf("test_weather: %d kiem tra DAT\n", g_checks);
  return 0;
}
