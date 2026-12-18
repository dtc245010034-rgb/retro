#include "proto.h"
#include <ArduinoJson.h>
#include <cmath>
#include <cstring>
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
  o["idleClock"] = s.idleClock;
  o["sound"] = s.sound;
  o["wifi"] = s.wifi;
  o["lat"] = s.lat;
  o["lon"] = s.lon;
  o["city"] = s.city;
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

std::string cmdSet(JsonObjectConst o, JsonVariantConst id, Model& m, ProtoHost& host, uint32_t now) {
  static const char* const kKeys[] = {"id", "cmd", "brightness", "theme", "clock", "idleSec", "idleClock", "sound", "tempOffset", "wifi", "lat", "lon", "city"};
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
  // idleClock ngoai 0..5 khong bao loi: sanitize dua ve 0 (xem plan)
  if (!getInt(o, "idleClock", has, v)) return failKey(id, "idleClock");
  if (has) s.idleClock = (uint8_t)(v < 0 || v > 5 ? 0 : v);
  JsonVariantConst snd = o["sound"];
  if (!snd.isNull()) {
    if (!snd.is<bool>()) return failKey(id, "sound");
    s.sound = snd.as<bool>();
  }
  JsonVariantConst wf = o["wifi"];
  if (!wf.isNull()) {
    if (!wf.is<bool>()) return failKey(id, "wifi");
    s.wifi = wf.as<bool>();
  }
  JsonVariantConst off = o["tempOffset"];
  if (!off.isNull()) {
    if (!off.is<float>() && !off.is<long>()) return failKey(id, "tempOffset");
    const float f = off.as<float>();
    if (!std::isfinite(f) || f < -10.0f || f > 10.0f) return failKey(id, "tempOffset");
    s.tempOffset = f;
  }
  JsonVariantConst la = o["lat"], lo = o["lon"];
  if (!la.isNull()) {
    if (!la.is<float>() && !la.is<long>()) return failKey(id, "lat");
    const float f = la.as<float>();
    if (!std::isfinite(f) || f < -90.0f || f > 90.0f) return failKey(id, "lat");
    s.lat = f;
  }
  if (!lo.isNull()) {
    if (!lo.is<float>() && !lo.is<long>()) return failKey(id, "lon");
    const float f = lo.as<float>();
    if (!std::isfinite(f) || f < -180.0f || f > 180.0f) return failKey(id, "lon");
    s.lon = f;
  }
  JsonVariantConst ct = o["city"];
  if (!ct.isNull()) {
    if (!ct.is<const char*>()) return failKey(id, "city");
    const std::string c = cleanText(ct.as<const char*>(), 24);
    if (c.empty()) return failKey(id, "city");
    s.city = c;
  }
  s = sanitize(s);
  if (s.wifi != m.cfg.wifi) host.wifi().setEnabled(s.wifi, now);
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

// Chuoi bat ky (SSID co the la byte la) -> chuoi dung cho khoa JSON
bool getStr(JsonObjectConst o, const char* k, bool& has, std::string& v) {
  JsonVariantConst x = o[k];
  has = !x.isNull();
  if (!has) return true;
  if (!x.is<const char*>()) return false;
  v = x.as<const char*>();
  return true;
}

std::string cmdWifi(const std::string& cmd, JsonObjectConst o, JsonVariantConst id, ProtoHost& host) {
  JsonDocument r;
  r["id"] = id;
  r["ok"] = true;
  if (cmd == "wifi_list") {
    JsonArray a = r["nets"].to<JsonArray>();
    for (const WifiNet& n : host.wifi().nets()) a.add(n.ssid);  // chi SSID, khong bao gio mat khau
    return dump(r);
  }
  if (cmd == "wifi_scan") {
    if (!host.wifiScan()) return fail(id, "scan failed");
    return dump(r);
  }
  bool has;
  std::string ssid, pass;
  if (!getStr(o, "ssid", has, ssid) || !has) return failKey(id, "ssid");
  if (cmd == "wifi_forget") {
    if (!host.wifi().forget(ssid)) return fail(id, "unknown ssid");
    return dump(r);
  }
  if (!getStr(o, "pass", has, pass)) return failKey(id, "pass");
  if (!host.wifi().add(ssid, pass)) {
    // add chi sai o do dai: ssid 1..32 byte, mat khau rong hoac 8..63
    const bool ssidOk = !ssid.empty() && ssid.size() <= 32;
    return failKey(id, ssidOk ? "pass" : "ssid");
  }
  return dump(r);
}

// ---- kho anh
std::string failImg(JsonVariantConst id, ImgErr e, bool withHave = false, uint32_t have = 0) {
  JsonDocument r;
  r["id"] = id;
  r["ok"] = false;
  r["err"] = imgErrName(e);
  if (withHave) r["have"] = have;
  return dump(r);
}

// base64 chuan (co '=' dem), nghiem: sai ky tu / do dai / dem la loi. out toi da kImgMaxChunk byte; too = true neu vuot.
int b64val(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  return c == '+' ? 62 : (c == '/' ? 63 : -1);
}
bool b64decode(const char* s, std::string& out, bool& tooBig) {
  tooBig = false;
  out.clear();
  const size_t n = std::strlen(s);
  if (n % 4 != 0) return false;
  if (n / 4 * 3 > kImgMaxChunk + 2) { tooBig = true; return false; }
  for (size_t i = 0; i < n; i += 4) {
    int v[4];
    int pad = 0;
    for (int k = 0; k < 4; ++k) {
      if (s[i + k] == '=') {
        if (i + 4 != n || k < 2) return false;  // dem chi o 1-2 vi tri cuoi cua nhom cuoi
        ++pad;
        v[k] = 0;
      } else {
        if (pad || (v[k] = b64val(s[i + k])) < 0) return false;
      }
    }
    const uint32_t x = ((uint32_t)v[0] << 18) | ((uint32_t)v[1] << 12) | ((uint32_t)v[2] << 6) | (uint32_t)v[3];
    out += (char)(x >> 16);
    if (pad < 2) out += (char)((x >> 8) & 0xFF);
    if (pad < 1) out += (char)(x & 0xFF);
  }
  if (out.size() > kImgMaxChunk) { tooBig = true; return false; }
  return true;
}

// So nguyen 64 bit trong [lo, hi]; khong phai so nguyen / ngoai khoang thi false.
bool getRange(JsonObjectConst o, const char* k, int64_t lo, int64_t hi, int64_t& v) {
  JsonVariantConst x = o[k];
  if (!x.is<int64_t>()) return false;
  v = x.as<int64_t>();
  return v >= lo && v <= hi;
}

std::string cmdImg(const std::string& cmd, JsonObjectConst o, JsonVariantConst id, ProtoHost& host, uint32_t now) {
  ImgStore& st = host.img();
  if (!st.mounted()) return failImg(id, ImgErr::NoFs);
  JsonDocument r;
  r["id"] = id;
  r["ok"] = true;
  int64_t v;
  if (cmd == "img_begin") {
    if (!o["name"].is<const char*>()) return failKey(id, "name");
    if (!getRange(o, "size", 0, 0x7FFFFFFF, v)) return failKey(id, "size");
    const uint32_t size = (uint32_t)v;
    if (!getRange(o, "crc", 0, 0xFFFFFFFFLL, v)) return failKey(id, "crc");
    const ImgErr e = st.start(o["name"].as<const char*>(), size, (uint32_t)v, now);
    if (e != ImgErr::Ok) return failImg(id, e);
  } else if (cmd == "img_chunk") {
    if (!getRange(o, "off", 0, 0x7FFFFFFF, v)) return failKey(id, "off");
    const uint32_t off = (uint32_t)v;
    if (!o["data"].is<const char*>()) return failKey(id, "data");
    std::string bin;
    bool tooBig;
    if (!b64decode(o["data"].as<const char*>(), bin, tooBig)) return tooBig ? failImg(id, ImgErr::TooBig) : failKey(id, "data");
    uint32_t have = 0;
    const ImgErr e = st.chunk(off, (const uint8_t*)bin.data(), bin.size(), now, have);
    if (e == ImgErr::Offset) return failImg(id, e, true, have);
    if (e != ImgErr::Ok) return failImg(id, e);
    r["have"] = have;
  } else if (cmd == "img_end") {
    int file = 0;
    const ImgErr e = st.finish(file);
    if (e != ImgErr::Ok) return failImg(id, e);
    r["file"] = file;
  } else if (cmd == "img_abort") {
    st.abort();
  } else if (cmd == "img_list") {
    JsonArray a = r["items"].to<JsonArray>();
    for (const ImgItem& it : st.items()) {
      JsonObject io = a.add<JsonObject>();
      io["file"] = it.file;
      io["name"] = it.name;
      io["size"] = it.size;
      io["frames"] = it.frames;
    }
    r["total"] = (uint32_t)st.total();
    r["used"] = (uint32_t)st.used();
  } else if (cmd == "img_del") {
    if (!getRange(o, "file", 0, 0x7FFFFFFF, v)) return failKey(id, "file");
    const ImgErr e = st.del((int)v);
    if (e != ImgErr::Ok) return failImg(id, e);
  } else {  // img_order
    if (!o["files"].is<JsonArrayConst>()) return failKey(id, "files");
    std::vector<int> files;
    for (JsonVariantConst x : o["files"].as<JsonArrayConst>()) {
      if (!x.is<int>()) return failKey(id, "files");
      files.push_back(x.as<int>());
    }
    const ImgErr e = st.order(files);
    if (e != ImgErr::Ok) return failImg(id, e);
  }
  return dump(r);
}

}  // namespace

std::string handleLine(const std::string& line, Model& m, ProtoHost& host, uint32_t now, Chan ch) {
  JsonDocument d;
  const DeserializationError e = deserializeJson(d, line, DeserializationOption::NestingLimit(4));
  if (e || !d.is<JsonObject>()) return fail(JsonVariantConst(), "bad json");
  JsonObjectConst o = d.as<JsonObjectConst>();
  JsonVariantConst id = o["id"];
  JsonVariantConst cv = o["cmd"];
  if (!cv.is<const char*>()) return fail(id, "no cmd");
  const std::string cmd = cv.as<const char*>();

  if (ch == Chan::Ble && !bleAllowed(cmd)) return fail(id, "not allowed");
  if (!host.gate().allow(ch, cmd, host.img().uploading())) return fail(id, "busy");

  if (cmd == "set") return cmdSet(o, id, m, host, now);
  if (cmd == "notify") return cmdNotify(o, id, m, host, now);

  if (cmd.compare(0, 4, "img_") == 0 && (cmd == "img_begin" || cmd == "img_chunk" || cmd == "img_end" || cmd == "img_abort" ||
                                           cmd == "img_list" || cmd == "img_del" || cmd == "img_order"))
  {
    const std::string rep = cmdImg(cmd, o, id, host, now);
    // phien bat dau thanh cong thi kenh nay giu; phien ket thuc/huy (ke ca do loi) thi nha cong
    if (host.img().uploading()) {
      if (cmd == "img_begin") host.gate().began(ch);
    } else {
      host.gate().ended();
    }
    return rep;
  }

  if (cmd == "wifi_add" || cmd == "wifi_forget" || cmd == "wifi_list" || cmd == "wifi_scan") return cmdWifi(cmd, o, id, host);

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
    r["idleImg"] = m.idle ? m.idleImg : -1;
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
    r["fetchStack"] = st.fetchStack;
    if (m.timeSrc.valid()) r["epoch"] = m.timeSrc.epochAt(now); else r["epoch"] = nullptr;
    {  // BLE: chi trang thai va kenh giu phien; khong bao gio co ma ghep
      static const char* const kBle[] = {"off", "nomem", "waiting", "pairing", "connected", "receiving"};
      JsonObject bo = r["ble"].to<JsonObject>();
      const unsigned bi = (unsigned)m.env.ble.state;
      bo["state"] = kBle[bi < 6 ? bi : 0];
      bo["owner"] = !host.gate().held() ? "none" : host.gate().owner() == Chan::Ble ? "ble" : "usb";
    }
    {  // thiet bi: chi ten/bat/mau/ok; khong MAC, khong LMK
      JsonArray da = r["devs"].to<JsonArray>();
      for (const Device& d : m.env.devs) {
        JsonObject o = da.add<JsonObject>();
        o["name"] = d.name;
        o["on"] = d.on;
        o["color"] = d.color;
        o["ok"] = d.ok;
      }
    }
    JsonObject wx = r["wx"].to<JsonObject>();
    wx["valid"] = m.env.wx.valid;
    if (m.env.wx.valid) {
      wx["temp"] = m.env.wx.temp;
      wx["desc"] = m.env.wx.desc;
      wx["city"] = m.env.wx.city;
      wx["updated"] = m.env.wx.updated;
    }
    JsonObject w = r["wifi"].to<JsonObject>();
    w["state"] = wifiStateName(m.env.wst);
    w["ssid"] = m.env.ssid;
    w["ip"] = m.env.ip;
    w["rssi"] = m.env.rssi;
    w["err"] = wifiErrName(m.env.werr);
    w["reason"] = host.wifi().lastReason();
  } else if (cmd == "time") {
    // epoch: giay UTC (so nguyen). PC gui khi cam USB; nguon moi nhat thang (xem TimeSource)
    JsonVariantConst ep = o["epoch"];
    // chi nhan 2023-11-14 .. 2100-01-01 (cung nguong voi nhanh NTP); ngoai khoang thi khong doi gio
    constexpr int64_t kEpochMin = 1700000000, kEpochMax = 4102444800;
    if (!ep.is<int64_t>()) return failKey(id, "epoch");
    const int64_t v = ep.as<int64_t>();
    if (v < kEpochMin || v > kEpochMax) return failKey(id, "epoch");
    m.timeSrc.fromPc(v, now);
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

std::string wifiEvent(WifiState st, int reason) {
  JsonDocument r;
  r["evt"] = "wifi";
  r["state"] = wifiStateName(st);
  r["reason"] = reason;
  return dump(r);
}

std::string scanEvent(const std::vector<ScanNet>& nets) {
  JsonDocument r;
  r["evt"] = "scan";
  JsonArray a = r["nets"].to<JsonArray>();
  for (const ScanNet& n : nets) {
    JsonObject o = a.add<JsonObject>();
    o["ssid"] = cleanText(n.ssid, 32);
    o["rssi"] = n.rssi;
    o["open"] = n.open;
  }
  return dump(r);
}
