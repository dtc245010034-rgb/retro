#include "settings.h"
#include <cmath>

static float round01(float v) { return std::round(v * 10.0f) / 10.0f; }

Settings sanitize(Settings s) {
  const Settings def;
  if (s.brightness < 5) s.brightness = 5;
  if (s.theme > 2) s.theme = def.theme;
  if (s.clock > 1) s.clock = def.clock;
  if (s.idleSec != 0 && s.idleSec != 30 && s.idleSec != 60 && s.idleSec != 300) s.idleSec = def.idleSec;
  if (!std::isfinite(s.tempOffset) || s.tempOffset < -10.0f || s.tempOffset > 10.0f) s.tempOffset = def.tempOffset;
  s.tempOffset = round01(s.tempOffset);
  if (s.tempOffset == 0.0f) s.tempOffset = 0.0f;  // bo -0
  return s;
}

bool sameSettings(const Settings& a, const Settings& b) {
  return a.brightness == b.brightness && a.theme == b.theme && a.clock == b.clock && a.idleSec == b.idleSec &&
         a.sound == b.sound && std::lround(a.tempOffset * 10.0f) == std::lround(b.tempOffset * 10.0f);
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
    s.sound = p.getUChar("sound", s.sound ? 1 : 0) != 0;
    s.tempOffset = p.getFloat("toff", s.tempOffset);
    p.end();
  }
  s = sanitize(s);
  g_saved = s;
  g_savedValid = true;
  return s;
}

void saveSettings(const Settings& in) {
  const Settings s = sanitize(in);
  if (g_savedValid && sameSettings(s, g_saved)) return;
  Preferences p;
  if (!p.begin(kNs, false)) return;
  const bool all = !g_savedValid;
  if (all || s.brightness != g_saved.brightness) p.putUChar("bri", s.brightness);
  if (all || s.theme != g_saved.theme) p.putUChar("theme", s.theme);
  if (all || s.clock != g_saved.clock) p.putUChar("clock", s.clock);
  if (all || s.idleSec != g_saved.idleSec) p.putUShort("idle", s.idleSec);
  if (all || s.sound != g_saved.sound) p.putUChar("sound", s.sound ? 1 : 0);
  if (all || std::lround(s.tempOffset * 10.0f) != std::lround(g_saved.tempOffset * 10.0f)) p.putFloat("toff", s.tempOffset);
  p.end();
  g_saved = s;
  g_savedValid = true;
}

void clearSpikeNvs() {
  Preferences p;
  if (!p.begin("spike", true)) return;  // khong co thi thoi, khong tao namespace moi
  p.end();
  if (p.begin("spike", false)) { p.clear(); p.end(); }
}
#endif
