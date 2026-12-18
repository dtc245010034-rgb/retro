// Test giao thuc USB (Task 6): lenh, tra loi, dong hong/dai, set tat-ca-hoac-khong.
#include <ArduinoJson.h>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <fstream>
#include <iterator>
#include "memfs.h"
#include "proto.h"
#include "settings.h"

static int g_checks = 0, g_fail = 0;
#define CHECK(c)                                                       \
  do {                                                                 \
    ++g_checks;                                                        \
    if (!(c)) { std::printf("FAIL dong %d: %s\n", __LINE__, #c); ++g_fail; } \
  } while (0)

struct FakeHost : ProtoHost {
  std::vector<uint16_t> beeps;
  int changed = 0;
  void beep(uint16_t ms) override { beeps.push_back(ms); }
  void settingsChanged() override { ++changed; }
  WifiMgr mgr;
  int scans = 0;
  WifiMgr& wifi() override { return mgr; }
  bool wifiScan() override { ++scans; return scanOk; }
  bool scanOk = true;
  MemFs fs;
  ImgStore store, bare;  // bare: chua gan FS (mount chua xong / that bai)
  bool useBare = false;
  FakeHost() { store.begin(fs); }
  ChanGate cgate;
  ChanGate& gate() override { return cgate; }
  ImgStore& img() override { return useBare ? bare : store; }
  Stats stats() override { Stats s; s.heap = 150000; s.minHeap = 130000; s.maxBlock = 110000; s.up = 42; s.uiUs = 900; s.drawUs = 12000; return s; }
};

static JsonDocument R;  // tra loi cuoi, da parse
static std::string raw;
static void run(Model& m, FakeHost& h, const std::string& line, uint32_t now = 1000) {
  raw = handleLine(line, m, h, now);
  R.clear();
  if (deserializeJson(R, raw)) { std::printf("tra loi khong phai JSON: %s\n", raw.c_str()); ++g_fail; }
  if (raw.find('\n') != std::string::npos) { std::printf("tra loi co xuong dong: %s\n", raw.c_str()); ++g_fail; }
}
static bool ok() { return R["ok"].is<bool>() && R["ok"].as<bool>(); }
static bool err(const char* e) { return R["ok"].is<bool>() && !R["ok"].as<bool>() && R["err"].is<const char*>() && std::string(R["err"].as<const char*>()) == e; }

static std::string b64(const std::string& in) {
  static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string o;
  size_t i = 0;
  for (; i + 2 < in.size(); i += 3) {
    uint32_t v = ((uint8_t)in[i] << 16) | ((uint8_t)in[i + 1] << 8) | (uint8_t)in[i + 2];
    o += t[v >> 18]; o += t[(v >> 12) & 63]; o += t[(v >> 6) & 63]; o += t[v & 63];
  }
  if (i + 1 == in.size()) { uint32_t v = (uint8_t)in[i] << 16; o += t[v >> 18]; o += t[(v >> 12) & 63]; o += "=="; }
  else if (i + 2 == in.size()) { uint32_t v = ((uint8_t)in[i] << 16) | ((uint8_t)in[i + 1] << 8); o += t[v >> 18]; o += t[(v >> 12) & 63]; o += t[(v >> 6) & 63]; o += '='; }
  return o;
}

int main() {
  // ---- hello, id
  {
    Model m; FakeHost h;
    run(m, h, R"({"id":7,"cmd":"hello"})");
    CHECK(ok() && R["id"] == 7 && R["fw"] == RETRO_FW && R["device"] == "retro");
    run(m, h, R"({"id":"abc","cmd":"hello"})"); CHECK(ok() && R["id"] == "abc");
    run(m, h, R"({"cmd":"hello"})"); CHECK(ok() && R["id"].isNull());
    CHECK(raw.find("\"id\":null") != std::string::npos);
    JsonDocument e; CHECK(!deserializeJson(e, helloEvent()) && e["evt"] == "hello" && e["fw"] == RETRO_FW);
  }
  // ---- dong hong
  {
    Model m; FakeHost h;
    for (const char* bad : {"{oops", "", "   ", "[1,2]", "42", "\"x\"", "null", "{\"id\":1,\"cmd\":\"hello\"", "\xff\xfe"}) {
      run(m, h, bad); CHECK(err("bad json")); CHECK(raw.find("\"id\":null") != std::string::npos);
    }
    std::string deep(500, '['); deep += std::string(500, ']');
    run(m, h, deep); CHECK(err("bad json"));
    run(m, h, R"({"id":3})"); CHECK(err("no cmd") && R["id"] == 3);
    run(m, h, R"({"id":3,"cmd":5})"); CHECK(err("no cmd"));
    run(m, h, R"({"id":4,"cmd":"format_flash"})"); CHECK(err("unknown cmd") && R["id"] == 4);
    CHECK(h.beeps.empty() && h.changed == 0);
    JsonDocument t; CHECK(!deserializeJson(t, tooLongReply()) && t["ok"] == false && t["err"] == "line too long");
  }
  // ---- status
  {
    Model m; FakeHost h;
    run(m, h, R"({"id":1,"cmd":"status"})");
    CHECK(ok() && R["temp"].isNull() && R["hum"].isNull());
    CHECK(R["fetchStack"] == -1);  // FakeHost: task HTTPS khong chay
    CHECK(raw.find("\"temp\":null") != std::string::npos && raw.find("\"hum\":null") != std::string::npos);
    CHECK(R["heap"] == 150000 && R["minHeap"] == 130000 && R["maxBlock"] == 110000 && R["up"] == 42);
    CHECK(R["uiUs"] == 900 && R["drawUs"] == 12000);
    CHECK(R["page"] == "home" && R["unread"] == 0 && R["notes"] == 0);
    CHECK(R["idle"] == false && R["idleImg"] == -1);
    CHECK(R["ble"]["state"] == "off" && R["ble"]["owner"] == "none");
    m.env.ble.state = BleState::Pairing; m.env.ble.passkey = 123456; h.cgate.began(Chan::Ble);
    run(m, h, R"({"id":1,"cmd":"status"})");
    CHECK(R["ble"]["state"] == "pairing" && R["ble"]["owner"] == "ble" && raw.find("123456") == std::string::npos && raw.find("passkey") == std::string::npos);
    h.cgate.began(Chan::Usb); m.env.ble.state = BleState::Receiving;
    run(m, h, R"({"id":1,"cmd":"status"})");
    CHECK(R["ble"]["state"] == "receiving" && R["ble"]["owner"] == "usb");
    h.cgate.ended();
    m.env = Env();
    m.idle = true; m.idleImg = 7;
    run(m, h, R"({"id":1,"cmd":"status"})");
    CHECK(ok() && R["idle"] == true && R["idleImg"] == 7);
    m.idleImg = -1;
    run(m, h, R"({"id":1,"cmd":"status"})");
    CHECK(ok() && R["idleImg"] == -1);  // dang cho nhung chua co anh (dong ho la roi)
    m.idle = false; m.idleImg = 9;
    run(m, h, R"({"id":1,"cmd":"status"})");
    CHECK(ok() && R["idleImg"] == -1);
    CHECK(R["cfg"]["brightness"] == 200 && R["cfg"]["theme"] == 0 && R["cfg"]["idleSec"] == 60 && R["cfg"]["sound"] == true);
    m.temp = 27.06f; m.hum = 61.6f; m.cfg.tempOffset = -1.5f; m.page = Page::Settings;
    run(m, h, R"({"id":2,"cmd":"status"})");
    CHECK(std::fabs(R["temp"].as<float>() - 25.6f) < 1e-3f && std::fabs(R["tempRaw"].as<float>() - 27.1f) < 1e-3f);
    CHECK(R["hum"] == 62 && R["page"] == "settings");
    // devs: dung truong, khong lo MAC/khoa
    CHECK(R["devs"].is<JsonArray>() && R["devs"].size() == 0);
    {
      Device d1; d1.name = "Đèn 1"; d1.on = true; d1.color = 4; d1.ok = true;
      Device d2; d2.name = "Đèn 2"; d2.on = false; d2.color = 0; d2.ok = false; d2.idx = 1;
      m.env.devs = {d1, d2};
      run(m, h, R"({"id":3,"cmd":"status"})");
      CHECK(ok() && R["devs"].size() == 2 && R["devs"][0]["name"] == "Đèn 1" && R["devs"][0]["on"] == true && R["devs"][0]["color"] == 4 && R["devs"][0]["ok"] == true);
      CHECK(R["devs"][1]["ok"] == false && R["devs"][1].size() == 4);
      CHECK(raw.find("mac") == std::string::npos && raw.find("lmk") == std::string::npos && raw.find("idx") == std::string::npos);
      m.env.devs.clear();
    }
    m.temp = NAN; m.hum = 50;
    run(m, h, R"({"id":2,"cmd":"status"})"); CHECK(R["temp"].isNull() && R["tempRaw"].isNull() && R["hum"] == 50);
  }
  // ---- notify
  {
    Model m; FakeHost h;
    run(m, h, R"({"id":5,"cmd":"notify","app":"Discord","sender":"Bạn Hoa","body":"Tối nay họp 🌿"})", 5000);
    CHECK(ok() && R["unread"] == 1);
    CHECK(m.notes.size() == 1 && m.notes[0].app == "Discord" && m.notes[0].body == "Tối nay họp");
    CHECK(m.notes[0].at == 1440);  // chua co gio
    CHECK(m.page == Page::Notify && m.lastInput == 5000);
    CHECK(h.beeps.size() == 1 && h.beeps[0] == 150);
    m.env.minutes = 9 * 60 + 41;
    run(m, h, R"({"id":6,"cmd":"notify","app":"Lịch","body":"x","beep":false})");
    CHECK(ok() && m.notes[0].at == 581 && h.beeps.size() == 1);
    run(m, h, R"({"id":6,"cmd":"notify","app":"Lịch","body":"y","at":75})");
    CHECK(ok() && m.notes[0].at == 75 && h.beeps.size() == 2);
    run(m, h, R"({"id":6,"cmd":"notify","app":"L","body":"y","at":5000})");
    CHECK(err("bad value"));
    m.cfg.sound = false;
    run(m, h, R"({"id":7,"cmd":"notify","app":"A","body":"im"})"); CHECK(ok() && h.beeps.size() == 2);
    run(m, h, R"({"id":8,"cmd":"notify","app":5,"body":"x"})"); CHECK(err("bad value"));
    run(m, h, R"({"id":8,"cmd":"notify","app":"A"})"); CHECK(err("no body"));
    run(m, h, R"({"id":8,"cmd":"notify","app":"A","body":"   "})"); CHECK(err("no body"));
    run(m, h, R"({"id":8,"cmd":"notify","body":"khong ten app"})"); CHECK(ok() && m.notes[0].app == "");
    std::string big = R"({"id":9,"cmd":"notify","app":"A","body":")" + std::string(1900, 'a') + "\"}";
    run(m, h, big); CHECK(ok() && m.notes[0].body.size() == 1024);
    for (int i = 0; i < 30; ++i) run(m, h, R"({"cmd":"notify","app":"A","body":"n"})");
    CHECK(m.notes.size() == 20 && R["unread"] == 20);
  }
  // ---- set
  {
    Model m; FakeHost h;
    run(m, h, R"({"id":10,"cmd":"set","brightness":0})");
    CHECK(err("bad value") && std::string(R["key"].as<const char*>()) == "brightness" && h.changed == 0);
    run(m, h, R"({"id":10,"cmd":"set","brightness":40})");
    CHECK(ok() && m.cfg.brightness == 40 && R["cfg"]["brightness"] == 40 && h.changed == 1);
    run(m, h, R"({"id":11,"cmd":"set","brightness":40})"); CHECK(ok() && h.changed == 1);  // khong doi thi khong bao
    run(m, h, R"({"id":12,"cmd":"set","brightness":255})"); CHECK(ok() && m.cfg.brightness == 255);
    run(m, h, R"({"id":13,"cmd":"set","theme":2,"clock":1,"idleSec":300,"sound":false,"tempOffset":-1.26})");
    CHECK(ok() && m.cfg.theme == 2 && m.cfg.clock == 1 && m.cfg.idleSec == 300 && !m.cfg.sound);
    CHECK(std::fabs(m.cfg.tempOffset + 1.3f) < 1e-4f && std::fabs(R["cfg"]["tempOffset"].as<float>() + 1.3f) < 1e-4f);
    // ngoai khoang: bao loi kem ten khoa, KHONG ap dung khoa nao trong lenh (ke ca khoa hop le dung truoc)
    Settings before = m.cfg; int c = h.changed;
    auto badKey = [&](const char* line, const char* key) {
      run(m, h, line);
      CHECK(err("bad value") && R["key"].is<const char*>() && std::string(R["key"].as<const char*>()) == key);
      CHECK(sameSettings(before, m.cfg) && h.changed == c);
    };
    badKey(R"({"id":14,"cmd":"set","brightness":100,"tempOffset":11})", "tempOffset");
    badKey(R"({"id":14,"cmd":"set","brightness":100,"tempOffset":-10.5})", "tempOffset");
    badKey(R"({"id":14,"cmd":"set","brightness":300})", "brightness");
    badKey(R"({"id":14,"cmd":"set","brightness":-4})", "brightness");
    badKey(R"({"id":14,"cmd":"set","theme":9})", "theme");
    badKey(R"({"id":14,"cmd":"set","theme":70000})", "theme");
    badKey(R"({"id":14,"cmd":"set","clock":9})", "clock");
    badKey(R"({"id":14,"cmd":"set","brightness":100,"idleSec":7})", "idleSec");
    // sai kieu hoac khoa la: khong doi gi
    badKey(R"({"id":15,"cmd":"set","brightness":100,"theme":"xanh"})", "theme");
    badKey(R"({"id":15,"cmd":"set","brightness":100,"sound":1})", "sound");
    badKey(R"({"id":15,"cmd":"set","brightness":1.5})", "brightness");
    badKey(R"({"id":15,"cmd":"set","tempOffset":"1"})", "tempOffset");
    run(m, h, R"({"id":15,"cmd":"set","brightness":100,"wifiPass":"x"})"); CHECK(err("unknown key") && R["key"].isNull());
    CHECK(sameSettings(before, m.cfg) && h.changed == c);
    run(m, h, R"({"id":16,"cmd":"set"})"); CHECK(ok() && h.changed == c);
    // khu vuc thoi tiet: lat/lon/city
    badKey(R"({"id":17,"cmd":"set","lat":91})", "lat");
    badKey(R"({"id":17,"cmd":"set","lat":-90.5})", "lat");
    badKey(R"({"id":17,"cmd":"set","lon":180.5})", "lon");
    badKey(R"({"id":17,"cmd":"set","lon":-181})", "lon");
    badKey(R"({"id":17,"cmd":"set","lat":"21"})", "lat");
    badKey(R"({"id":17,"cmd":"set","brightness":100,"lon":null,"city":5})", "city");
    badKey(R"({"id":17,"cmd":"set","city":"\ud83d\ude00"})", "city");  // chi con emoji -> rong sau cleanText
    run(m, h, R"({"id":18,"cmd":"set","lat":10.78,"lon":106.7,"city":"TP. Hồ Chí Minh dài quá hai mươi bốn byte"})");
    CHECK(ok() && std::fabs(m.cfg.lat - 10.78f) < 1e-4f && std::fabs(m.cfg.lon - 106.7f) < 1e-4f);
    CHECK(m.cfg.city.size() <= 24 && m.cfg.city.rfind("TP. Hồ", 0) == 0 && R["cfg"]["city"] == m.cfg.city.c_str());
    CHECK(std::fabs(R["cfg"]["lat"].as<float>() - 10.78f) < 1e-4f);
    run(m, h, R"({"id":19,"cmd":"set","lat":-90,"lon":180})"); CHECK(ok() && m.cfg.lat == -90.0f && m.cfg.lon == 180.0f);
    run(m, h, R"({"id":19,"cmd":"set","lat":21,"lon":105})"); CHECK(ok() && m.cfg.lat == 21.0f);
  }
  // ---- beep
  {
    Model m; FakeHost h;
    run(m, h, R"({"id":20,"cmd":"beep","ms":50})"); CHECK(ok() && h.beeps.back() == 50);
    run(m, h, R"({"id":21,"cmd":"beep"})"); CHECK(ok() && h.beeps.back() == 100);
    run(m, h, R"({"id":22,"cmd":"beep","ms":99999})"); CHECK(ok() && h.beeps.back() == 2000);
    run(m, h, R"({"id":23,"cmd":"beep","ms":0})"); CHECK(ok() && h.beeps.back() == 1);
    run(m, h, R"({"id":24,"cmd":"beep","ms":"dai"})"); CHECK(err("bad value") && h.beeps.size() == 4);
    m.cfg.sound = false;  // beep la lenh thu coi, chay ca khi tat am bao
    run(m, h, R"({"id":25,"cmd":"beep","ms":30})"); CHECK(ok() && h.beeps.back() == 30);
  }
  // ---- Wi-Fi (Task 7)
  {
    Model m; FakeHost h;
    const std::string pw = "matkhau123";
    run(m, h, R"({"id":1,"cmd":"wifi_add"})"); CHECK(!ok() && h.mgr.nets().empty());
    run(m, h, R"({"id":1,"cmd":"wifi_add","ssid":""})"); CHECK(!ok());
    run(m, h, R"({"id":1,"cmd":"wifi_add","ssid":5})"); CHECK(!ok());
    run(m, h, R"({"id":1,"cmd":"wifi_add","ssid":"Dog","pass":"ngan"})"); CHECK(!ok() && h.mgr.nets().empty());
    run(m, h, R"({"id":1,"cmd":"wifi_add","ssid":"Dog","pass":7})"); CHECK(!ok());
    run(m, h, R"({"id":2,"cmd":"wifi_add","ssid":"Dog","pass":"matkhau123"})");
    CHECK(ok() && raw.find(pw) == std::string::npos && h.mgr.nets().size() == 1 && h.mgr.nets()[0].pass == pw);
    run(m, h, R"({"id":3,"cmd":"wifi_add","ssid":"402"})"); CHECK(ok() && h.mgr.nets().size() == 2);  // mang mo: khong co pass
    run(m, h, R"({"id":4,"cmd":"wifi_list"})");
    CHECK(ok() && R["nets"].size() == 2 && R["nets"][0] == "Dog" && R["nets"][1] == "402");
    CHECK(raw.find(pw) == std::string::npos && raw.find("\"pass\"") == std::string::npos);
    m.env.ssid = "Dog"; m.env.ip = "192.168.1.9"; m.env.rssi = -55; m.env.wst = WifiState::Failed; m.env.werr = WifiErr::BadPass;
    h.mgr.onDisconnected(15, 0);
    run(m, h, R"({"id":5,"cmd":"status"})");
    CHECK(ok() && raw.find(pw) == std::string::npos && raw.find("\"pass\"") == std::string::npos);
    CHECK(R["wifi"]["state"] == "failed" && R["wifi"]["ssid"] == "Dog" && R["wifi"]["ip"] == "192.168.1.9" && R["wifi"]["rssi"] == -55);
    CHECK(R["wifi"]["err"] == "badpass" && R["wifi"]["reason"] == 15 && R["cfg"]["wifi"] == true);
    run(m, h, R"({"id":6,"cmd":"wifi_forget","ssid":"Dog"})"); CHECK(ok() && h.mgr.nets().size() == 1);
    run(m, h, R"({"id":6,"cmd":"wifi_forget","ssid":"Dog"})"); CHECK(!ok());
    run(m, h, R"({"id":6,"cmd":"wifi_forget"})"); CHECK(!ok());
    run(m, h, R"({"id":7,"cmd":"wifi_scan"})"); CHECK(ok() && h.scans == 1);
    h.scanOk = false; run(m, h, R"({"id":7,"cmd":"wifi_scan"})"); CHECK(!ok() && h.scans == 2);
    // bat tat
    run(m, h, R"({"id":8,"cmd":"set","wifi":false})");
    CHECK(ok() && m.cfg.wifi == false && R["cfg"]["wifi"] == false && !h.mgr.enabled() && h.changed == 1);
    run(m, h, R"({"id":9,"cmd":"set","wifi":"co"})"); CHECK(!ok() && R["key"] == "wifi" && !h.mgr.enabled());
    run(m, h, R"({"id":10,"cmd":"set","wifi":true})"); CHECK(ok() && h.mgr.enabled() && m.cfg.wifi);
    // su kien
    JsonDocument e;
    CHECK(!deserializeJson(e, wifiEvent(WifiState::Failed, 15)) && e["evt"] == "wifi" && e["state"] == "failed" && e["reason"] == 15);
    std::vector<ScanNet> sn = {{"Dog", -50, false}, {"Cafe \xF0\x9F\x98\x80 Vi\xE1\xBB\x87t", -70, true}};
    const std::string se = scanEvent(sn);
    CHECK(!deserializeJson(e, se) && e["evt"] == "scan" && e["nets"].size() == 2);
    CHECK(e["nets"][0]["ssid"] == "Dog" && e["nets"][0]["rssi"] == -50 && e["nets"][0]["open"] == false && e["nets"][1]["open"] == true);
    CHECK(e["nets"][1]["ssid"] == "Cafe Vi\xE1\xBB\x87t");  // emoji bi loc, chu Viet giu
    CHECK(se.find('\n') == std::string::npos);
  }
  // ---- LineReader
  {
    auto feed = [](LineReader& r, const std::string& s, std::vector<std::string>& lines, int& tooLong) {
      for (char c : s) {
        LineReader::Res x = r.feed(c);
        if (x == LineReader::Res::Line) lines.push_back(r.line());
        if (x == LineReader::Res::TooLong) ++tooLong;
      }
    };
    LineReader r; std::vector<std::string> L; int tl = 0;
    feed(r, "abc\n", L, tl); CHECK(L.size() == 1 && L[0] == "abc" && tl == 0);
    feed(r, "de\r\n\n\r\n  \nfg", L, tl); CHECK(L.size() == 2 && L[1] == "de");
    feed(r, "h\n", L, tl); CHECK(L.size() == 3 && L[2] == "fgh");
    feed(r, std::string(5000, 'x') + "\n", L, tl); CHECK(L.size() == 3 && tl == 1);
    feed(r, R"({"cmd":"status"})" "\n", L, tl); CHECK(L.size() == 4 && L[3] == R"({"cmd":"status"})" && tl == 1);
    feed(r, std::string(kMaxLine, 'y') + "\n", L, tl); CHECK(L.size() == 5 && L[4].size() == kMaxLine && tl == 1);
    feed(r, std::string(kMaxLine + 1, 'z') + "\n", L, tl); CHECK(L.size() == 5 && tl == 2);
    feed(r, std::string("\xff\0q\n", 4), L, tl); CHECK(L.size() == 6 && L[5].size() == 3);
  }
  // ---- time{epoch}: nguon PC, ok; thieu/khong phai so nguyen -> khoa "epoch"
  {
    Model m; FakeHost h;
    run(m, h, R"({"id":9,"cmd":"time","epoch":1796230800})", 5000);
    CHECK(ok() && R["id"] == 9);
    CHECK(m.timeSrc.valid() && m.timeSrc.epochAt(5000) == 1796230800);
    run(m, h, R"({"id":10,"cmd":"time"})"); CHECK(err("bad value") && R["key"] == "epoch");
    run(m, h, R"({"id":10,"cmd":"time","epoch":"1796230800"})"); CHECK(err("bad value") && R["key"] == "epoch");
    run(m, h, R"({"id":10,"cmd":"time","epoch":1.5})"); CHECK(err("bad value") && R["key"] == "epoch");
    CHECK(m.timeSrc.epochAt(5000) == 1796230800);  // loi thi khong doi gio
  }
  // ---- time{epoch}: ngoai 1700000000..4102444800 thi khoa "epoch", khong doi gio
  {
    Model m; FakeHost h;
    run(m, h, R"({"id":11,"cmd":"time","epoch":1699999999})"); CHECK(err("bad value") && R["key"] == "epoch");
    run(m, h, R"({"id":11,"cmd":"time","epoch":4102444801})"); CHECK(err("bad value") && R["key"] == "epoch");
    run(m, h, R"({"id":11,"cmd":"time","epoch":0})"); CHECK(err("bad value") && R["key"] == "epoch");
    run(m, h, R"({"id":11,"cmd":"time","epoch":-5})"); CHECK(err("bad value") && R["key"] == "epoch");
    run(m, h, R"({"id":11,"cmd":"time","epoch":9223372036854775807})"); CHECK(err("bad value") && R["key"] == "epoch");
    CHECK(!m.timeSrc.valid());
    run(m, h, R"({"id":12,"cmd":"time","epoch":1700000000})"); CHECK(ok());
    run(m, h, R"({"id":13,"cmd":"time","epoch":4102444800})"); CHECK(ok());
    CHECK(m.timeSrc.epochAt(1000) == 4102444800);
  }
  // ---- idleClock: 0..5 (goc duoi phai, giua, an, duoi trai, tren trai, tren phai); ngoai khoang -> 0 (khong bao loi)
  {
    Model m; FakeHost h;
    CHECK(m.cfg.idleClock == 0);
    run(m, h, R"({"id":1,"cmd":"set","idleClock":2})"); CHECK(ok() && R["cfg"]["idleClock"] == 2 && m.cfg.idleClock == 2 && h.changed == 1);
    run(m, h, R"({"id":1,"cmd":"set","idleClock":1})"); CHECK(ok() && R["cfg"]["idleClock"] == 1);
    run(m, h, R"({"id":1,"cmd":"set","idleClock":5})"); CHECK(ok() && R["cfg"]["idleClock"] == 5 && m.cfg.idleClock == 5);
    run(m, h, R"({"id":1,"cmd":"set","idleClock":6})"); CHECK(ok() && R["cfg"]["idleClock"] == 0);
    run(m, h, R"({"id":1,"cmd":"set","idleClock":7})"); CHECK(ok() && R["cfg"]["idleClock"] == 0 && m.cfg.idleClock == 0);
    run(m, h, R"({"id":1,"cmd":"set","idleClock":-1})"); CHECK(ok() && m.cfg.idleClock == 0);
    run(m, h, R"({"id":1,"cmd":"set","idleClock":"1"})"); CHECK(err("bad value") && R["key"] == "idleClock");
    run(m, h, R"({"id":1,"cmd":"set","idleClock":1.5})"); CHECK(err("bad value") && R["key"] == "idleClock");
    m.cfg.idleClock = 1;
    run(m, h, R"({"id":2,"cmd":"status"})"); CHECK(ok() && R["cfg"]["idleClock"] == 1);
  }
  // ---- img_* khi chua gan LittleFS: moi lenh tra "no fs"
  {
    Model m; FakeHost h; h.useBare = true;
    for (const char* c : {R"({"id":1,"cmd":"img_begin","name":"a","size":10,"crc":1})", R"({"id":1,"cmd":"img_chunk","off":0,"data":"YWJj"})",
                          R"({"id":1,"cmd":"img_end"})", R"({"id":1,"cmd":"img_abort"})", R"({"id":1,"cmd":"img_list"})",
                          R"({"id":1,"cmd":"img_del","file":1})", R"({"id":1,"cmd":"img_order","files":[]})"}) {
      run(m, h, c); CHECK(err("no fs"));
    }
    run(m, h, R"({"id":2,"cmd":"status"})"); CHECK(ok());  // phan con lai van chay
  }
  // ---- img_*
  {
    Model m; FakeHost h;
    std::ifstream f("tests/host/data/rv/anim3.rv", std::ios::binary);
    std::string file((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    CHECK(file.size() > 2048);
    const uint32_t crc = crc32Update(0, (const uint8_t*)file.data(), file.size());
    auto begin = [&](const std::string& name, size_t size, uint32_t c) {
      run(m, h, "{\"id\":5,\"cmd\":\"img_begin\",\"name\":\"" + name + "\",\"size\":" + std::to_string(size) + ",\"crc\":" + std::to_string(c) + "}");
    };
    auto chunk = [&](size_t off, const std::string& data) {
      run(m, h, "{\"id\":6,\"cmd\":\"img_chunk\",\"off\":" + std::to_string(off) + ",\"data\":\"" + b64(data) + "\"}");
    };
    run(m, h, R"({"id":4,"cmd":"img_list"})");
    CHECK(ok() && R["items"].as<JsonArrayConst>().size() == 0 && R["total"] == 8u << 20 && R["used"].as<unsigned>() < 100);
    run(m, h, R"({"id":4,"cmd":"img_end"})"); CHECK(err("no upload"));
    chunk(0, "abc"); CHECK(err("no upload"));
    begin("Mèo", file.size(), crc); CHECK(ok() && R["id"] == 5);
    chunk(0, file.substr(0, 1024)); CHECK(ok() && R["have"] == 1024 && R["id"] == 6);
    chunk(5, "xx"); CHECK(err("offset") && R["have"] == 1024);
    for (size_t off = 1024; off < file.size(); off += 1024) { chunk(off, file.substr(off, 1024)); CHECK(ok()); }
    run(m, h, R"({"id":8,"cmd":"img_end"})"); CHECK(ok() && R["file"].is<int>());
    const int fno = R["file"].as<int>();
    run(m, h, R"({"id":9,"cmd":"img_list"})");
    CHECK(ok() && R["items"].size() == 1 && R["items"][0]["file"] == fno && R["items"][0]["name"] == "Mèo" &&
          R["items"][0]["size"] == file.size() && R["items"][0]["frames"] == 3 && R["used"].as<unsigned>() > file.size());
    // thu tu / xoa
    begin("B", file.size(), crc); CHECK(ok());
    for (size_t off = 0; off < file.size(); off += 1024) chunk(off, file.substr(off, 1024));
    run(m, h, R"({"id":8,"cmd":"img_end"})"); CHECK(ok());
    const int f2 = R["file"].as<int>();
    run(m, h, "{\"id\":3,\"cmd\":\"img_order\",\"files\":[" + std::to_string(f2) + "," + std::to_string(fno) + "]}"); CHECK(ok());
    run(m, h, R"({"id":9,"cmd":"img_list"})"); CHECK(R["items"][0]["file"] == f2);
    run(m, h, "{\"id\":3,\"cmd\":\"img_order\",\"files\":[" + std::to_string(f2) + "]}"); CHECK(err("order"));
    run(m, h, R"({"id":3,"cmd":"img_order","files":"x"})"); CHECK(err("bad value") && R["key"] == "files");
    run(m, h, "{\"id\":3,\"cmd\":\"img_del\",\"file\":" + std::to_string(f2) + "}"); CHECK(ok());
    run(m, h, "{\"id\":3,\"cmd\":\"img_del\",\"file\":" + std::to_string(f2) + "}"); CHECK(err("no file"));
    run(m, h, R"({"id":3,"cmd":"img_del"})"); CHECK(err("bad value") && R["key"] == "file");
    // CRC sai, bo dang
    begin("C", file.size(), crc + 1); CHECK(ok());
    for (size_t off = 0; off < file.size(); off += 1024) chunk(off, file.substr(off, 1024));
    run(m, h, R"({"id":8,"cmd":"img_end"})"); CHECK(err("crc"));
    begin("C", 100, 0); CHECK(ok());
    run(m, h, R"({"id":8,"cmd":"img_abort"})"); CHECK(ok());
    run(m, h, R"({"id":8,"cmd":"img_abort"})"); CHECK(ok());  // khong co phien van ok
    chunk(0, "abc"); CHECK(err("no upload"));
    // tham so sai
    begin(std::string(41, 'a'), 100, 0); CHECK(err("bad name"));
    begin("a", 2000000, 0); CHECK(err("too big"));
    run(m, h, R"({"id":3,"cmd":"img_begin","size":10,"crc":1})"); CHECK(err("bad value") && R["key"] == "name");
    run(m, h, R"({"id":3,"cmd":"img_begin","name":"a","size":"x","crc":1})"); CHECK(err("bad value") && R["key"] == "size");
    run(m, h, R"({"id":3,"cmd":"img_begin","name":"a","size":10,"crc":-1})"); CHECK(err("bad value") && R["key"] == "crc");
    run(m, h, R"({"id":3,"cmd":"img_begin","name":"a","size":10,"crc":4294967296})"); CHECK(err("bad value") && R["key"] == "crc");
    run(m, h, R"({"id":3,"cmd":"img_begin","name":"a","size":10,"crc":4294967295})"); CHECK(ok());
    // base64 hong
    for (const char* bad : {"@@@@", "abc", "ab=c", "a===", "YWJj\\n"}) {
      run(m, h, std::string("{\"id\":6,\"cmd\":\"img_chunk\",\"off\":0,\"data\":\"") + bad + "\"}");
      CHECK(err("bad value") && R["key"] == "data");
    }
    run(m, h, R"({"id":6,"cmd":"img_chunk","off":0})"); CHECK(err("bad value") && R["key"] == "data");
    run(m, h, R"({"id":6,"cmd":"img_chunk","data":"YWJj"})"); CHECK(err("bad value") && R["key"] == "off");
    h.store.abort();
    // 1024 byte that vua kMaxLine; 1025 thi too big
    begin("big", 5000, 0); CHECK(ok());
    {
      const std::string d(1024, '\xAB');
      const std::string line = "{\"id\":123456,\"cmd\":\"img_chunk\",\"off\":1048576,\"data\":\"" + b64(d) + "\"}";
      CHECK(line.size() < kMaxLine);
      LineReader r; LineReader::Res last = LineReader::Res::None;
      for (char c : line + "\n") last = r.feed(c);
      CHECK(last == LineReader::Res::Line);
      chunk(0, d); CHECK(ok() && R["have"] == 1024);
      chunk(1024, std::string(1025, 'x')); CHECK(err("too big"));
    }
  }
  if (g_fail) { std::printf("test_proto: %d / %d THAT BAI\n", g_fail, g_checks); return 1; }
  std::printf("test_proto: %d kiem tra DAT\n", g_checks);
  return 0;
}
