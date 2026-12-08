#include "settings.h"
#include <cmath>
#include "text.h"

static float round01(float v) { return std::round(v * 10.0f) / 10.0f; }

Settings sanitize(Settings s) {
  const Settings def;
  if (s.brightness < 5) s.brightness = 5;
  if (s.theme > 2) s.theme = def.theme;
  if (s.clock > 1) s.clock = def.clock;
  if (s.idleClock > 2) s.idleClock = def.idleClock;
  if (s.idleSec != 0 && s.idleSec != 30 && s.idleSec != 60 && s.idleSec != 300) s.idleSec = def.idleSec;
  if (!std::isfinite(s.tempOffset) || s.tempOffset < -10.0f || s.tempOffset > 10.0f) s.tempOffset = def.tempOffset;
  s.tempOffset = round01(s.tempOffset);
  if (s.tempOffset == 0.0f) s.tempOffset = 0.0f;  // bo -0
  // khu vuc: toa do sai ve mac dinh, lam tron 4 chu so (so sanh va luu on dinh); ten qua cleanText, rong thi ve mac dinh
  if (!std::isfinite(s.lat) || s.lat < -90.0f || s.lat > 90.0f) s.lat = def.lat;
  if (!std::isfinite(s.lon) || s.lon < -180.0f || s.lon > 180.0f) s.lon = def.lon;
  s.lat = std::round(s.lat * 10000.0f) / 10000.0f;
  s.lon = std::round(s.lon * 10000.0f) / 10000.0f;
  if (s.lat == 0.0f) s.lat = 0.0f;
  if (s.lon == 0.0f) s.lon = 0.0f;
  s.city = cleanText(s.city, 24);
  if (s.city.empty()) s.city = def.city;
  return s;
}

bool sameSettings(const Settings& a, const Settings& b) {
  return a.brightness == b.brightness && a.theme == b.theme && a.clock == b.clock && a.idleSec == b.idleSec && a.idleClock == b.idleClock &&
         a.sound == b.sound && a.wifi == b.wifi && std::lround(a.tempOffset * 10.0f) == std::lround(b.tempOffset * 10.0f) &&
         a.lat == b.lat && a.lon == b.lon && a.city == b.city;
}

#ifdef ARDUINO
#include <Preferences.h>

static const char* kNs = "retro";
static Settings g_saved;        // gia tri dang nam trong flash
static bool g_savedValid = false;

Settings loadSettings() {
  Settings s;
  Preferences p;
  if (p.begin(kNs, true)) {  // chi doc; namespace chua co thi begin tra false -> dung mac dinh
    s.brightness = p.getUChar("bri", s.brightness);
    s.theme = p.getUChar("theme", s.theme);
    s.clock = p.getUChar("clock", s.clock);
    s.idleSec = p.getUShort("idle", s.idleSec);
    s.idleClock = p.getUChar("iclk", s.idleClock);
    s.sound = p.getUChar("sound", s.sound ? 1 : 0) != 0;
    s.tempOffset = p.getFloat("toff", s.tempOffset);
    s.wifi = p.getUChar("wifi", s.wifi ? 1 : 0) != 0;
    s.lat = p.getFloat("lat", s.lat);
    s.lon = p.getFloat("lon", s.lon);
    if (p.isKey("city")) { const String c = p.getString("city", ""); s.city = std::string(c.c_str(), c.length()); }
    p.end();
  }
  s = sanitize(s);
  g_saved = s;
  g_savedValid = true;
  return s;
}

bool saveSettings(const Settings& in) {
  const Settings s = sanitize(in);
  if (g_savedValid && sameSettings(s, g_saved)) return true;
  Preferences p;
  if (!p.begin(kNs, false)) return false;
  const bool all = !g_savedValid;
  bool ok = true;
  if (all || s.brightness != g_saved.brightness) ok &= p.putUChar("bri", s.brightness) > 0;
  if (all || s.theme != g_saved.theme) ok &= p.putUChar("theme", s.theme) > 0;
  if (all || s.clock != g_saved.clock) ok &= p.putUChar("clock", s.clock) > 0;
  if (all || s.idleSec != g_saved.idleSec) ok &= p.putUShort("idle", s.idleSec) > 0;
  if (all || s.idleClock != g_saved.idleClock) ok &= p.putUChar("iclk", s.idleClock) > 0;
  if (all || s.sound != g_saved.sound) ok &= p.putUChar("sound", s.sound ? 1 : 0) > 0;
  if (all || s.wifi != g_saved.wifi) ok &= p.putUChar("wifi", s.wifi ? 1 : 0) > 0;
  if (all || s.lat != g_saved.lat) ok &= p.putFloat("lat", s.lat) > 0;
  if (all || s.lon != g_saved.lon) ok &= p.putFloat("lon", s.lon) > 0;
  if (all || s.city != g_saved.city) ok &= p.putString("city", s.city.c_str()) > 0;
  if (all || std::lround(s.tempOffset * 10.0f) != std::lround(g_saved.tempOffset * 10.0f)) ok &= p.putFloat("toff", s.tempOffset) > 0;
  p.end();
  if (!ok) return false;  // g_saved giu nguyen: lan sau van thay khac biet va ghi lai
  g_saved = s;
  g_savedValid = true;
  return true;
}

void clearSpikeNvs() {
  Preferences p;
  if (!p.begin("spike", true)) return;  // khong co thi thoi, khong tao namespace moi
  p.end();
  if (p.begin("spike", false)) { p.clear(); p.end(); }
}
#endif
