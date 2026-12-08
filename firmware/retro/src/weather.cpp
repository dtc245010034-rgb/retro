#include "weather.h"
#include <ArduinoJson.h>
#include <cmath>
#include <cstdio>
#include <cstring>

WxCode wmo(int code) {
  switch (code) {
    case 0: return {WxIcon::Sun, "Nắng"};
    case 1: return {WxIcon::Sun, "Ít mây"};
    case 2: return {WxIcon::Part, "Ít mây"};
    case 3: return {WxIcon::Cloud, "Nhiều mây"};
    case 45: case 48: return {WxIcon::Cloud, "Sương mù"};
    case 51: case 53: case 55: case 56: case 57: return {WxIcon::Rain, "Mưa phùn"};
    case 61: case 63: case 65: case 66: case 67: return {WxIcon::Rain, "Mưa"};
    case 71: case 73: case 75: case 77: return {WxIcon::Cloud, "Tuyết"};
    case 80: case 81: case 82: return {WxIcon::Rain, "Mưa rào"};
    case 85: case 86: return {WxIcon::Cloud, "Tuyết"};
    case 95: case 96: case 99: return {WxIcon::Rain, "Dông"};
    default: return {WxIcon::Cloud, "Không rõ"};
  }
}

std::string openMeteoUrl(float lat, float lon) {
  char b[256];
  std::snprintf(b, sizeof b,
                "https://api.open-meteo.com/v1/forecast?latitude=%.2f&longitude=%.2f"
                "&current=temperature_2m,weather_code,wind_speed_10m,precipitation_probability"
                "&daily=weather_code,temperature_2m_max,temperature_2m_min&forecast_days=4&timezone=Asia%%2FHo_Chi_Minh",
                (double)lat, (double)lon);
  return b;
}

namespace {

// Thu trong tuan (0 = Chu nhat) cua "YYYY-MM-DD"; -1 neu sai dinh dang hoac ngay vo ly.
int dowOf(const char* s) {
  if (!s) return -1;
  int y, m, d;
  char tail;
  if (std::sscanf(s, "%4d-%2d-%2d%c", &y, &m, &d, &tail) != 3) return -1;
  if (std::strlen(s) != 10 || y < 2000 || y > 2100 || m < 1 || m > 12 || d < 1 || d > 31) return -1;
  // ngay (so nguyen) tu 1970-01-01, thuat toan days_from_civil
  const int yy = y - (m <= 2);
  const int era = yy / 400;
  const int yoe = yy - era * 400;
  const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  const long days = (long)era * 146097 + doe - 719468;
  return (int)(((days % 7) + 11) % 7);  // 1970-01-01 la thu 5
}

bool num(JsonVariantConst v, double lo, double hi, double& out) {
  if (!v.is<double>()) return false;
  const double d = v.as<double>();
  if (!std::isfinite(d) || d < lo || d > hi) return false;
  out = d;
  return true;
}

}  // namespace

bool parseOpenMeteo(const char* json, size_t len, Weather& out) {
  if (!json || len == 0) return false;
  JsonDocument d;
  if (deserializeJson(d, json, len)) return false;
  JsonObjectConst cur = d["current"];
  JsonObjectConst day = d["daily"];
  if (cur.isNull() || day.isNull()) return false;

  Weather w = out;  // chi gan vao out khi moi thu da hop le
  double t, wind, rain = 0;
  if (!num(cur["temperature_2m"], -90, 70, t) || !num(cur["wind_speed_10m"], 0, 500, wind)) return false;
  if (!cur["weather_code"].is<int>()) return false;
  const WxCode c = wmo(cur["weather_code"].as<int>());
  if (!cur["precipitation_probability"].isNull() && !num(cur["precipitation_probability"], 0, 100, rain)) return false;
  w.temp = (int)std::lround(t);
  w.wind = (int)std::lround(wind);
  w.rain = (int)std::lround(rain);
  w.icon = c.icon;
  w.desc = c.desc;

  JsonArrayConst tm = day["time"], wc = day["weather_code"], hi = day["temperature_2m_max"], lo = day["temperature_2m_min"];
  if (tm.size() < 4 || wc.size() < 4 || hi.size() < 4 || lo.size() < 4) return false;
  static const char* const kDow[7] = {"CN", "T2", "T3", "T4", "T5", "T6", "T7"};
  for (int i = 0; i < 3; ++i) {
    const int k = i + 1;  // bo hom nay (chi so 0)
    double h, l;
    if (!tm[k].is<const char*>() || !wc[k].is<int>() || !num(hi[k], -90, 70, h) || !num(lo[k], -90, 70, l)) return false;
    const int dw = dowOf(tm[k].as<const char*>());
    if (dw < 0) return false;
    w.days[i].dow = kDow[dw];
    w.days[i].icon = wmo(wc[k].as<int>()).icon;
    w.days[i].hi = (int)std::lround(h);
    w.days[i].lo = (int)std::lround(l);
  }
  w.valid = true;
  out = w;
  return true;
}

std::string hhmm(int minutes) {
  if (minutes < 0 || minutes >= 1440) return "";
  char b[8];
  std::snprintf(b, sizeof b, "%02d:%02d", minutes / 60, minutes % 60);
  return b;
}

uint32_t WxSchedule::backoffMs(int fails) {
  static const uint32_t kMin[5] = {1, 2, 4, 8, 15};
  const int i = fails < 1 ? 0 : (fails > 5 ? 4 : fails - 1);
  return kMin[i] * 60000u;
}

bool WxSchedule::due(uint32_t now) {
  if (!immediate_ && (int32_t)(now - at_) >= 0) immediate_ = true;  // chot: khong mat han khi millis tran
  return immediate_;
}

void WxSchedule::onResult(bool ok, uint32_t now) {
  immediate_ = false;
  if (ok) { fails_ = 0; at_ = now + kOkMs; }
  else { if (fails_ < 1000) ++fails_; at_ = now + backoffMs(fails_); }
}

bool WxFlow::setRegion(float lat, float lon) {
  const int la = (int)std::lround(lat * 100.0f), lo = (int)std::lround(lon * 100.0f);
  const bool changed = regionKnown_ && (la != lat100_ || lo != lon100_);
  if (changed) {
    sched.requestNow();
    if (inflight_) stale_ = true;
  }
  regionKnown_ = true;
  lat100_ = la;
  lon100_ = lo;
  return changed;
}

bool WxFlow::timedOut(uint32_t now) {
  if (!inflight_ || (int32_t)(now - deadline_) < 0) return false;
  inflight_ = false;
  if (stale_) { stale_ = false; sched.requestNow(); }  // khu vuc da doi: khong tinh la loi, lay lai ngay
  else sched.onResult(false, now);
  return true;
}

bool WxFlow::shouldSend(uint32_t now, bool canFetch) { return !inflight_ && sched.due(now) && canFetch; }

uint32_t WxFlow::sent(uint32_t now) {
  inflight_ = true;
  stale_ = false;
  deadline_ = now + kDeadlineMs;
  return ++id_;
}

bool WxFlow::accept(uint32_t id) {
  if (!inflight_ || id != id_) return false;  // tre (da qua han) hoac khong phai yeu cau hien tai
  if (stale_) { inflight_ = false; stale_ = false; sched.requestNow(); return false; }
  return true;
}
