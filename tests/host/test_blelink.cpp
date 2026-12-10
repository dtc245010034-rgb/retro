// Test loi BLE (Task 21): cat goi, danh sach lenh BLE, cong gac kenh, loc lenh trong handleLine.
#include <ArduinoJson.h>
#include <cstdio>
#include <string>
#include <vector>
#include "memfs.h"
#include "proto.h"

static int g_checks = 0, g_fail = 0;
#define CHECK(c)                                                       \
  do {                                                                 \
    ++g_checks;                                                        \
    if (!(c)) { std::printf("FAIL dong %d: %s\n", __LINE__, #c); ++g_fail; } \
  } while (0)

struct FakeHost : ProtoHost {
  void beep(uint16_t) override {}
  void settingsChanged() override {}
  WifiMgr mgr;
  WifiMgr& wifi() override { return mgr; }
  bool wifiScan() override { return true; }
  MemFs fs;
  ImgStore store;
  ChanGate cgate;
  FakeHost() { store.begin(fs); }
  ImgStore& img() override { return store; }
  ChanGate& gate() override { return cgate; }
  Stats stats() override { return Stats(); }
};

static std::string join(const std::vector<std::string>& v) {
  std::string s;
  for (const auto& p : v) s += p;
  return s;
}

int main() {
  // ---- splitPackets
  {
    auto a = splitPackets("a", 244);
    CHECK(a.size() == 1 && a[0] == "a\n");
    const std::string l600(600, 'x');
    auto b = splitPackets(l600, 244);
    CHECK(b.size() == 3 && b[0].size() == 244 && b[1].size() == 244 && b[2].size() == 113);
    CHECK(join(b) == l600 + "\n");
    auto c = splitPackets("abc", 0);  // maxLen 0 khong treo
    CHECK(join(c) == "abc\n");
    auto d = splitPackets("", 244);
    CHECK(d.size() == 1 && d[0] == "\n");
    auto e = splitPackets(std::string(243, 'y'), 244);  // vua khit 244 gom ca '\n'
    CHECK(e.size() == 1 && e[0].size() == 244);
    auto f = splitPackets(std::string(244, 'y'), 244);
    CHECK(f.size() == 2 && f[1] == "\n");
    auto g = splitPackets("abcde", 2);
    CHECK(g.size() == 3 && join(g) == "abcde\n");
  }
  // ---- bleAllowed
  {
    int n = 0;
    for (const char* c : {"hello", "img_list", "img_begin", "img_chunk", "img_end", "img_abort", "img_del", "img_order"}) {
      CHECK(bleAllowed(c));
      ++n;
    }
    CHECK(n == 8);
    for (const char* c : {"set", "wifi_add", "status", "notify", "wifi_scan", "beep", "time", "", "img_x"}) CHECK(!bleAllowed(c));
  }
  // ---- ChanGate
  {
    ChanGate g;
    CHECK(!g.held());
    CHECK(g.allow(Chan::Usb, "img_begin", false));
    g.began(Chan::Usb);
    CHECK(g.held() && g.owner() == Chan::Usb);
    CHECK(!g.allow(Chan::Ble, "img_chunk", true));
    CHECK(!g.allow(Chan::Ble, "img_begin", true));
    CHECK(!g.allow(Chan::Ble, "img_end", true));
    CHECK(!g.allow(Chan::Ble, "img_abort", true));
    CHECK(g.allow(Chan::Usb, "img_chunk", true));
    for (const char* c : {"img_list", "img_del", "img_order"}) CHECK(g.allow(Chan::Ble, c, true));
    g.ended();
    CHECK(!g.held());
    CHECK(g.allow(Chan::Ble, "img_begin", false));
    g.began(Chan::Ble);
    CHECK(g.owner() == Chan::Ble && !g.allow(Chan::Usb, "img_chunk", true));
  }
  // ---- handleLine qua kenh BLE
  {
    Model m; FakeHost h;
    const int theme = m.cfg.theme;
    JsonDocument r;
    std::string s = handleLine(R"({"id":1,"cmd":"set","theme":1})", m, h, 1000, Chan::Ble);
    CHECK(s == R"({"id":1,"ok":false,"err":"not allowed"})");
    CHECK(m.cfg.theme == theme);
    s = handleLine(R"({"id":2,"cmd":"status"})", m, h, 1000, Chan::Ble);
    CHECK(s == R"({"id":2,"ok":false,"err":"not allowed"})");
    s = handleLine(R"({"id":3,"cmd":"hello"})", m, h, 1000, Chan::Ble);
    CHECK(!deserializeJson(r, s) && r["ok"] == true);

    // USB giu phien: BLE bi busy, USB van di tiep
    s = handleLine(R"({"id":4,"cmd":"img_begin","name":"a","size":10,"crc":1})", m, h, 1000);
    CHECK(!deserializeJson(r, s) && r["ok"] == true);
    CHECK(h.gate().held() && h.gate().owner() == Chan::Usb);
    s = handleLine(R"({"id":5,"cmd":"img_begin","name":"b","size":10,"crc":1})", m, h, 1001, Chan::Ble);
    CHECK(s == R"({"id":5,"ok":false,"err":"busy"})");
    s = handleLine(R"({"id":6,"cmd":"img_chunk","off":0,"data":"YWJj"})", m, h, 1002, Chan::Ble);
    CHECK(s == R"({"id":6,"ok":false,"err":"busy"})");
    s = handleLine(R"({"id":7,"cmd":"img_list"})", m, h, 1003, Chan::Ble);
    CHECK(!deserializeJson(r, s) && r["ok"] == true);
    s = handleLine(R"({"id":8,"cmd":"img_chunk","off":0,"data":"YWJj"})", m, h, 1004);
    CHECK(!deserializeJson(r, s) && r["ok"] == true);
    // USB huy -> nha cong -> BLE bat dau duoc
    s = handleLine(R"({"id":9,"cmd":"img_abort"})", m, h, 1005);
    CHECK(!deserializeJson(r, s) && r["ok"] == true && !h.gate().held());
    s = handleLine(R"({"id":10,"cmd":"img_begin","name":"b","size":10,"crc":1})", m, h, 1006, Chan::Ble);
    CHECK(!deserializeJson(r, s) && r["ok"] == true);
    CHECK(h.gate().held() && h.gate().owner() == Chan::Ble);
    s = handleLine(R"({"id":11,"cmd":"img_chunk","off":0,"data":"YWJj"})", m, h, 1007);
    CHECK(s == R"({"id":11,"ok":false,"err":"busy"})");
    s = handleLine(R"({"id":12,"cmd":"img_abort"})", m, h, 1008, Chan::Ble);
    CHECK(!deserializeJson(r, s) && r["ok"] == true && !h.gate().held());
  }
  // ---- cong gac: img_begin hong, USB giu phien, het gio ImgStore, dong BLE hong
  {
    Model m; FakeHost h;
    JsonDocument r;
    // img_begin that bai (qua lon) tren BLE: khong giu cong
    std::string s = handleLine(R"({"id":1,"cmd":"img_begin","name":"a","size":99999999,"crc":1})", m, h, 1000, Chan::Ble);
    CHECK(!deserializeJson(r, s) && r["ok"] == false && r["err"] != "busy");
    CHECK(!h.gate().held() && !h.img().uploading());
    s = handleLine(R"({"id":2,"cmd":"img_begin","name":"","size":10,"crc":1})", m, h, 1000, Chan::Ble);
    CHECK(!deserializeJson(r, s) && r["ok"] == false);
    CHECK(!h.gate().held());
    // ngay sau do USB bat dau duoc
    s = handleLine(R"({"id":3,"cmd":"img_begin","name":"u","size":6,"crc":1})", m, h, 1001);
    CHECK(!deserializeJson(r, s) && r["ok"] == true && h.gate().held() && h.gate().owner() == Chan::Usb);
    s = handleLine(R"({"id":4,"cmd":"img_chunk","off":0,"data":"YWJj"})", m, h, 1002);
    CHECK(!deserializeJson(r, s) && r["ok"] == true && r["have"] == 3);
    // BLE img_abort/img_end/img_begin hong khi USB giu phien: busy, phien USB con nguyen
    s = handleLine(R"({"id":5,"cmd":"img_abort"})", m, h, 1003, Chan::Ble);
    CHECK(s == R"({"id":5,"ok":false,"err":"busy"})");
    s = handleLine(R"({"id":6,"cmd":"img_end"})", m, h, 1004, Chan::Ble);
    CHECK(s == R"({"id":6,"ok":false,"err":"busy"})");
    s = handleLine(R"({"id":7,"cmd":"img_begin","name":"a","size":99999999,"crc":1})", m, h, 1005, Chan::Ble);
    CHECK(s == R"({"id":7,"ok":false,"err":"busy"})");
    CHECK(h.img().uploading() && h.gate().held() && h.gate().owner() == Chan::Usb);
    s = handleLine(R"({"id":8,"cmd":"img_chunk","off":3,"data":"ZGVm"})", m, h, 1006);
    CHECK(!deserializeJson(r, s) && r["ok"] == true && r["have"] == 6);
    // dong BLE hong khi USB giu phien: loi, khong dong den phien
    for (const char* bad : {"not json", "[]", "{\"id\":9}", "{\"id\":9,\"cmd\":5}", "{\"id\":9,\"cmd\":\"img_chunk\",\"off\":\"x\"}", "{", ""}) {
      s = handleLine(bad, m, h, 1007, Chan::Ble);
      CHECK(!deserializeJson(r, s) && r["ok"] == false);
      CHECK(h.img().uploading() && h.gate().held() && h.gate().owner() == Chan::Usb);
    }
    // USB bo cuoc 30 s: ImgStore tu huy; app nha cong gac; BLE bat dau duoc
    h.img().tick(1006 + 30001);
    CHECK(!h.img().uploading());
    if (h.gate().held() && !h.img().uploading()) h.gate().ended();  // giong app.cpp
    CHECK(!h.gate().held());
    s = handleLine(R"({"id":10,"cmd":"img_begin","name":"b","size":10,"crc":1})", m, h, 40000, Chan::Ble);
    CHECK(!deserializeJson(r, s) && r["ok"] == true && h.gate().owner() == Chan::Ble);
    // dong hong tu BLE giua phien BLE: phien van con, chunk dung van chay
    s = handleLine("not json", m, h, 40001, Chan::Ble);
    CHECK(!deserializeJson(r, s) && r["ok"] == false);
    CHECK(h.img().uploading() && h.gate().held() && h.gate().owner() == Chan::Ble);
    s = handleLine(R"({"id":11,"cmd":"img_chunk","off":0,"data":"YWJj"})", m, h, 40002, Chan::Ble);
    CHECK(!deserializeJson(r, s) && r["ok"] == true && r["have"] == 3);
  }
  if (g_fail) { std::printf("test_blelink: %d / %d THAT BAI\n", g_fail, g_checks); return 1; }
  // ---- ByteRing: tran hang doi, dong tot ke tiep khong bi ghep
  {
    ByteRing r(16);
    LineReader rd;
    std::vector<std::string> lines; int tooLong = 0;
    auto drain = [&]() {
      for (;;) {
        const int dr = r.takeDrop();
        if (dr == 1) rd.discardLine();
        else if (dr == 2) { rd = LineReader(); ++tooLong; }
        uint8_t c;
        if (!r.pop(c)) break;
        LineReader::Res x = rd.feed((char)c);
        if (x == LineReader::Res::Line) lines.push_back(rd.line());
        else if (x == LineReader::Res::TooLong) ++tooLong;
      }
    };
    auto put = [&](const std::string& s) { r.push((const uint8_t*)s.data(), s.size()); };
    // (1) byte roi khong co '\n': bo phan con lai cua dong den het dong, dong ke tiep nguyen ven
    put("{\"a\":1}\n");                 // 8 byte
    put("{\"b\":2222");                 // 9 byte, byte cuoi bi roi
    drain();
    CHECK(lines.size() == 1 && lines[0] == "{\"a\":1}" && tooLong == 0);
    put("22}\n{\"c\":3}\n");
    drain();
    CHECK(lines.size() == 2 && lines[1] == "{\"c\":3}" && tooLong == 1);
    // (2) byte roi co '\n' (mat ca duoi dong lan xuong dong): dong hong bao loi dung mot lan, dong ke tiep KHONG bi nuot
    put("{\"a\":1}\n");                 // 8 byte
    put("{\"b\":22}\n");                // 9 byte, '\n' cuoi bi roi
    drain();
    CHECK(lines.size() == 3 && lines[2] == "{\"a\":1}" && tooLong == 2);
    put("{\"d\":4}\n"); drain();
    CHECK(lines.size() == 4 && lines[3] == "{\"d\":4}" && tooLong == 2);
    // clear bo byte dang cho va diem roi
    put("0123456789abcdefXYZ"); r.clear(); put("{\"e\":5}\n"); drain();
    CHECK(lines.size() == 5 && lines[4] == "{\"e\":5}" && tooLong == 2);
  }
  std::printf("test_blelink: %d kiem tra DAT\n", g_checks);
  return 0;
}
