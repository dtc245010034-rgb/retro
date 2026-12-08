#include "proto.h"
#include <ArduinoJson.h>
#include <cmath>
#include "settings.h"
#include "text.h"

LineReader::Res LineReader::feed(char c) {
  if (done_) { buf_.clear(); done_ = false; }
  if (c == '\r') return Res::None;
  if (c == '\n') {
    if (over_) { over_ = false; buf_.clear(); return Res::TooLong; }
    if (buf_.find_first_not_of(" \t") == std::string::npos) { buf_.clear(); return Res::None; }
    done_ = true;
    return Res::Line;
  }
  if (over_) return Res::None;
  if (buf_.size() >= kMaxLine) { over_ = true; buf_.clear(); buf_.shrink_to_fit(); return Res::None; }
  buf_.push_back(c);
  return Res::None;
}

namespace {

std::string dump(const JsonDocument& d) {
  std::string s;
  serializeJson(d, s);
  return s;
}

std::string fail(JsonVariantConst id, const char* e) {
  JsonDocument r;
  r["id"] = id;
  r["ok"] = false;
  r["err"] = e;
  return dump(r);
}

std::string failKey(JsonVariantConst id, const char* key) {
  JsonDocument r;
  r["id"] = id;
  r["ok"] = false;
  r["err"] = "bad value";
  r["key"] = key;
  return dump(r);
}

const char* pageName(Page p) {
  switch (p) {
    case Page::Home: return "home";
    case Page::Weather: return "weather";
    case Page::Notify: return "notify";
    case Page::Devices: return "devices";
    case Page::Settings: return "settings";
  }
  return "home";
}

void putCfg(JsonObject o, const Settings& s) {
  o["brightness"] = s.brightness;
  o["theme"] = s.theme;
  o["clock"] = s.clock;
  o["idleSec"] = s.idleSec;
  o["sound"] = s.sound;
  o["tempOffset"] = std::round(s.tempOffset * 10.0f) / 10.0f;
}

// so 1 chu so thap phan; NaN thanh null (JSON khong co so gia)
void put1(JsonObject o, const char* k, float v) {
  if (std::isnan(v)) o[k] = nullptr;
  else o[k] = std::round(v * 10.0f) / 10.0f;
}

// Doc mot so nguyen. Tra false neu co khoa ma khong phai so nguyen.
bool getInt(JsonObjectConst o, const char* k, bool& has, long& v) {
  JsonVariantConst x = o[k];
  has = !x.isNull();
  if (!has) return true;
  if (!x.is<long>()) return false;
  v = x.as<long>();
  return true;
}

std::string cmdSet(JsonObjectConst o, JsonVariantConst id, Model& m, ProtoHost& host) {
  static const char* const kKeys[] = {"id", "cmd", "brightness", "theme", "clock", "idleSec", "sound", "tempOffset"};
  for (JsonPairConst kv : o) {
    bool known = false;
    for (const char* k : kKeys) if (kv.key() == k) { known = true; break; }
    if (!known) return fail(id, "unknown key");
  }
  Settings s = m.cfg;
  bool has;
  long v;
  // ca lenh phai hop le (dung kieu, trong khoang) truoc khi doi bat cu muc nao; sai thi bao khoa sai, khong doi gi
  if (!getInt(o, "brightness", has, v) || (has && (v < 5 || v > 255))) return failKey(id, "brightness");
  if (has) s.brightness = (uint8_t)v;
  if (!getInt(o, "theme", has, v) || (has && (v < 0 || v > 2))) return failKey(id, "theme");
  if (has) s.theme = (uint8_t)v;
  if (!getInt(o, "clock", has, v) || (has && (v < 0 || v > 1))) return failKey(id, "clock");
  if (has) s.clock = (uint8_t)v;
  if (!getInt(o, "idleSec", has, v) || (has && v != 0 && v != 30 && v != 60 && v != 300)) return failKey(id, "idleSec");
  if (has) s.idleSec = (uint16_t)v;
  JsonVariantConst snd = o["sound"];
  if (!snd.isNull()) {
    if (!snd.is<bool>()) return failKey(id, "sound");
    s.sound = snd.as<bool>();
  }
  JsonVariantConst off = o["tempOffset"];
  if (!off.isNull()) {
    if (!off.is<float>() && !off.is<long>()) return failKey(id, "tempOffset");
    const float f = off.as<float>();
    if (!std::isfinite(f) || f < -10.0f || f > 10.0f) return failKey(id, "tempOffset");
    s.tempOffset = f;
  }
  s = sanitize(s);
  if (!sameSettings(s, m.cfg)) {
    m.cfg = s;
    host.settingsChanged();
  }
  JsonDocument r;
  r["id"] = id;
  r["ok"] = true;
  putCfg(r["cfg"].to<JsonObject>(), m.cfg);
  return dump(r);
}

std::string cmdNotify(JsonObjectConst o, JsonVariantConst id, Model& m, ProtoHost& host, uint32_t now) {
  for (const char* k : {"app", "sender", "body"}) {
    JsonVariantConst x = o[k];
    if (!x.isNull() && !x.is<const char*>()) return fail(id, "bad value");
  }
  JsonVariantConst bp = o["beep"], at = o["at"];
  if (!bp.isNull() && !bp.is<bool>()) return fail(id, "bad value");
  if (!at.isNull() && (!at.is<long>() || at.as<long>() < 0 || at.as<long>() > 1440)) return fail(id, "bad value");
  Notification n;
  n.app = o["app"] | "";
  n.sender = o["sender"] | "";
  n.body = o["body"] | "";
  if (cleanText(n.body, 8).empty()) return fail(id, "no body");
  n.at = !at.isNull() ? (uint32_t)at.as<long>() : (m.env.minutes >= 0 ? (uint32_t)m.env.minutes : 1440u);
  m.addNote(n, now);  // addNote tu loc chu (cleanText) va cat do dai
  if ((bp | true) && m.cfg.sound) host.beep(150);
  JsonDocument r;
  r["id"] = id;
  r["ok"] = true;
  r["unread"] = m.unread();
  return dump(r);
}

}  // namespace

std::string handleLine(const std::string& line, Model& m, ProtoHost& host, uint32_t now) {
  JsonDocument d;
  const DeserializationError e = deserializeJson(d, line, DeserializationOption::NestingLimit(4));
  if (e || !d.is<JsonObject>()) return fail(JsonVariantConst(), "bad json");
  JsonObjectConst o = d.as<JsonObjectConst>();
  JsonVariantConst id = o["id"];
  JsonVariantConst cv = o["cmd"];
  if (!cv.is<const char*>()) return fail(id, "no cmd");
  const std::string cmd = cv.as<const char*>();

  if (cmd == "set") return cmdSet(o, id, m, host);
  if (cmd == "notify") return cmdNotify(o, id, m, host, now);

  JsonDocument r;
  r["id"] = id;
  r["ok"] = true;
  if (cmd == "hello") {
    r["device"] = "retro";
    r["fw"] = RETRO_FW;
  } else if (cmd == "status") {
    JsonObject ro = r.as<JsonObject>();
    put1(ro, "temp", std::isnan(m.temp) ? NAN : m.temp + m.cfg.tempOffset);
    put1(ro, "tempRaw", m.temp);
    if (std::isnan(m.hum)) r["hum"] = nullptr;
    else r["hum"] = (long)std::lround(m.hum);
    r["page"] = pageName(m.page);
    r["idle"] = m.idle;
    r["notes"] = (unsigned)m.notes.size();
    r["unread"] = m.unread();
    putCfg(r["cfg"].to<JsonObject>(), m.cfg);
    const ProtoHost::Stats st = host.stats();
    r["heap"] = st.heap;
    r["minHeap"] = st.minHeap;
    r["maxBlock"] = st.maxBlock;
    r["up"] = st.up;
    r["uiUs"] = st.uiUs;
    r["drawUs"] = st.drawUs;
    r["saveErr"] = st.saveErr;
  } else if (cmd == "beep") {
    JsonVariantConst ms = o["ms"];
    long v = 100;
    if (!ms.isNull()) {
      if (!ms.is<long>()) return fail(id, "bad value");
      v = ms.as<long>();
    }
    host.beep((uint16_t)(v < 1 ? 1 : (v > 2000 ? 2000 : v)));
  } else {
    return fail(id, "unknown cmd");
  }
  return dump(r);
}

std::string tooLongReply() { return fail(JsonVariantConst(), "line too long"); }

std::string helloEvent() {
  JsonDocument r;
  r["evt"] = "hello";
  r["device"] = "retro";
  r["fw"] = RETRO_FW;
  return dump(r);
}
