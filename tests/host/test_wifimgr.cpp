// Test quan ly Wi-Fi (Task 7): phan loai ma loi, danh sach mang, thu tu thu, nghi giua vong, sai mat khau.
#include <cstdio>
#include <string>
#include "wifimgr.h"

static int g_checks = 0, g_fail = 0;
#define CHECK(c)                                                       \
  do {                                                                 \
    ++g_checks;                                                        \
    if (!(c)) { std::printf("FAIL dong %d: %s\n", __LINE__, #c); ++g_fail; } \
  } while (0)

using Act = WifiMgr::Act;

int main() {
  // ---- classifyReason: 0/36 da gap tren mang dung -> khong phai sai mat khau
  CHECK(classifyReason(15) == WifiErr::BadPass && classifyReason(202) == WifiErr::BadPass && classifyReason(204) == WifiErr::BadPass);
  CHECK(classifyReason(201) == WifiErr::NoAp);
  CHECK(classifyReason(0) == WifiErr::None);
  CHECK(classifyReason(36) == WifiErr::Other && classifyReason(2) == WifiErr::Other && classifyReason(-1) == WifiErr::Other);
  CHECK(barsFromRssi(-50) == 3 && barsFromRssi(-60) == 3 && barsFromRssi(-61) == 2 && barsFromRssi(-70) == 2);
  CHECK(barsFromRssi(-71) == 1 && barsFromRssi(-80) == 1 && barsFromRssi(-81) == 0 && barsFromRssi(0) == 0);
  CHECK(std::string(wifiStateName(WifiState::Connected)) == "connected" && std::string(wifiErrName(WifiErr::BadPass)) == "badpass");

  // ---- add: kiem do dai
  {
    WifiMgr w;
    CHECK(!w.add("", "") && !w.add(std::string(33, 'a'), ""));
    CHECK(w.add(std::string(32, 'a'), ""));          // 32 byte, mang mo
    CHECK(!w.add("x", "1234567") && !w.add("x", std::string(64, 'p')));
    CHECK(w.add("x", "12345678") && w.add("y", std::string(63, 'p')));
    CHECK(!w.add(std::string("a\0b", 3), ""));
    CHECK(w.nets().size() == 3);
    CHECK(w.add("\xF0\x9F\x93\xB6" "Nh\xC3\xA0", ""));  // emoji + chu Viet: byte bat ky
  }
  // ---- day 5 thi bo mang cu nhat; trung ssid thi thay
  {
    WifiMgr w;
    for (const char* s : {"a", "b", "c", "d", "e"}) CHECK(w.add(s, ""));
    CHECK(w.nets().size() == 5);
    CHECK(w.add("f", ""));
    CHECK(w.nets().size() == 5 && w.nets()[0].ssid == "b" && w.nets()[4].ssid == "f");
    CHECK(w.add("c", "matkhau123"));
    CHECK(w.nets().size() == 5);
    bool found = false;
    for (const WifiNet& n : w.nets()) if (n.ssid == "c") { found = true; CHECK(n.pass == "matkhau123"); }
    CHECK(found);
    CHECK(w.forget("c") && w.nets().size() == 4 && !w.forget("c"));
  }
  // ---- khong co mang
  {
    WifiMgr w;
    CHECK(w.tick(0) == Act::None && w.state() == WifiState::NoSaved && w.target() == nullptr);
    CHECK(w.tick(100000) == Act::None);
  }
  // ---- mot mang: Begin, het 20 s, nghi 30 s, 60 s, 120 s, 120 s
  {
    WifiMgr w;
    w.add("Dog", "matkhau123");
    CHECK(w.tick(0) == Act::Begin && w.state() == WifiState::Connecting && w.target() && w.target()->ssid == "Dog");
    CHECK(w.tick(19999) == Act::None && w.state() == WifiState::Connecting);
    CHECK(w.tick(20000) == Act::None && w.state() == WifiState::Failed);  // het vong, nghi
    CHECK(w.tick(49999) == Act::None);
    CHECK(w.tick(50000) == Act::Begin && w.state() == WifiState::Connecting);
    CHECK(w.tick(70000) == Act::None);                                      // vong 2 hong luc 70000, nghi 60 s
    CHECK(w.tick(129999) == Act::None && w.tick(130000) == Act::Begin);
    CHECK(w.tick(150000) == Act::None);                                     // nghi 120 s
    CHECK(w.tick(269999) == Act::None && w.tick(270000) == Act::Begin);
    CHECK(w.tick(290000) == Act::None && w.tick(409999) == Act::None && w.tick(410000) == Act::Begin);  // van 120 s
  }
  // ---- nhieu mang: sang mang ke sau 20 s; mang noi gan nhat dung truoc
  {
    WifiMgr w;
    w.add("A", ""); w.add("B", ""); w.add("C", "");
    CHECK(w.tick(0) == Act::Begin && w.target()->ssid == "A");
    CHECK(w.tick(20000) == Act::Begin && w.target()->ssid == "B");
    w.onConnected(25000);
    CHECK(w.state() == WifiState::Connected && w.lastErr() == WifiErr::None && w.tick(26000) == Act::None);
    // mat mang: thu B truoc, roi A, C
    w.onDisconnected(200, 30000);
    CHECK(w.state() == WifiState::Connecting && w.lastReason() == 200 && w.lastErr() == WifiErr::Other);
    CHECK(w.tick(30001) == Act::Begin && w.target()->ssid == "B");
    CHECK(w.tick(50001) == Act::Begin && w.target()->ssid == "A");
    CHECK(w.tick(70001) == Act::Begin && w.target()->ssid == "C");
    CHECK(w.tick(90001) == Act::None && w.state() == WifiState::Failed);
    CHECK(w.tick(120000) == Act::None && w.tick(120001) == Act::Begin && w.target()->ssid == "B");  // nghi 30 s
    w.onConnected(121000);
    // noi lai thanh cong thi dem nghi bat dau lai tu 30 s
    w.onDisconnected(200, 130000);
    CHECK(w.tick(130000) == Act::Begin);
    CHECK(w.tick(150000) == Act::Begin && w.tick(170000) == Act::Begin && w.tick(190000) == Act::None);
    CHECK(w.tick(219999) == Act::None && w.tick(220000) == Act::Begin);
  }
  // ---- ma loi khong ro (0, 36) trong luc noi: thu lai cung mang, khong bao sai mat khau
  {
    WifiMgr w;
    w.add("Dog", "matkhau123");
    CHECK(w.tick(0) == Act::Begin);
    for (int i = 0; i < 4; ++i) { w.onDisconnected(i % 2 ? 36 : 0, 100 + i * 5000); CHECK(w.tick(100 + i * 5000 + 2000) == Act::Begin); }
    CHECK(w.lastErr() != WifiErr::BadPass && w.target() && w.state() == WifiState::Connecting);
    w.onConnected(19000);
    CHECK(w.state() == WifiState::Connected);
  }
  // ---- sai mat khau 2 lan lien tiep: bo mang do cho toi khi add lai
  {
    WifiMgr w;
    w.add("A", "matkhau123"); w.add("B", "matkhau456");
    CHECK(w.tick(0) == Act::Begin && w.target()->ssid == "A");
    w.onDisconnected(15, 1000);
    CHECK(w.lastErr() == WifiErr::BadPass && w.lastReason() == 15);
    CHECK(w.tick(1100) == Act::None);                              // cho 2 s roi thu lai cung mang
    CHECK(w.tick(3000) == Act::Begin && w.target()->ssid == "A");
    w.onDisconnected(15, 4000);
    CHECK(w.tick(4000) == Act::Begin && w.target()->ssid == "B");   // A bi bo, sang B ngay
    w.onDisconnected(2, 5000);
    CHECK(w.tick(24000) == Act::None && w.state() == WifiState::Failed);  // B het 20 s: het vong, nghi
    for (uint32_t t = 24000; t < 53000; t += 1000) CHECK(w.tick(t) == Act::None);
    w.add("A", "matkhauMOI");                                       // add lai -> thu lai ngay, khong doi het nghi
    CHECK(w.tick(53001) == Act::Begin && w.target()->ssid == "A");  // vong moi theo thu tu luu: A truoc, B sau
    CHECK(w.tick(73001) == Act::Begin && w.target()->ssid == "B");
  }
  {
    WifiMgr w;
    w.add("A", "matkhau123");
    CHECK(w.tick(0) == Act::Begin);
    w.onDisconnected(202, 100); w.onDisconnected(204, 200);         // 2 lan lien tiep (ma khac nhau van la sai mat khau)
    CHECK(w.tick(300) == Act::None && w.state() == WifiState::Failed && w.lastErr() == WifiErr::BadPass);
    CHECK(w.tick(10000000) == Act::None);
    w.add("A", "matkhau999");
    CHECK(w.tick(10000001) == Act::Begin);
  }
  {  // sai mat khau xen ma khac: khong lien tiep
    WifiMgr w;
    w.add("A", "matkhau123");
    w.tick(0);
    w.onDisconnected(15, 100); w.onDisconnected(201, 200); w.onDisconnected(15, 300);
    CHECK(w.tick(3000) == Act::Begin && w.state() == WifiState::Connecting);
  }
  // ---- 201 -> NoAp
  {
    WifiMgr w;
    w.add("A", ""); w.tick(0);
    w.onDisconnected(201, 500);
    CHECK(w.lastErr() == WifiErr::NoAp && w.lastReason() == 201);
    w.tick(20000);
    CHECK(w.state() == WifiState::Failed && w.lastErr() == WifiErr::NoAp);
  }
  // ---- bat / tat
  {
    WifiMgr w;
    w.add("A", "");
    CHECK(w.tick(0) == Act::Begin);
    w.setEnabled(false, 100);
    CHECK(w.state() == WifiState::Off && w.tick(100) == Act::Disconnect && w.tick(101) == Act::None && w.state() == WifiState::Off);
    w.onDisconnected(8, 150);
    CHECK(w.state() == WifiState::Off && w.tick(30000) == Act::None);
    w.setEnabled(true, 40000);
    CHECK(w.tick(40000) == Act::Begin && w.state() == WifiState::Connecting);
  }
  // ---- ma 8 luc dang Connected la mat ket noi that: thu lai; luc khac thi bo qua
  {
    WifiMgr w;
    w.add("A", "");
    w.tick(0); w.onConnected(1000);
    w.onDisconnected(8, 2000);
    CHECK(w.state() == WifiState::Connecting && w.lastReason() == 8);
    CHECK(w.tick(2000) == Act::Begin && w.target()->ssid == "A");
    w.onDisconnected(8, 2500);  // dang Connecting: bo qua, khong len lich thu lai
    CHECK(w.tick(5000) == Act::None && w.state() == WifiState::Connecting);
  }
  // ---- quen mang dang noi: ngat roi thu mang khac
  {
    WifiMgr w;
    w.add("A", ""); w.add("B", "");
    w.tick(0); w.onConnected(1000);
    CHECK(w.forget("A"));
    CHECK(w.tick(2000) == Act::Disconnect);
    CHECK(w.tick(2001) == Act::Begin && w.target()->ssid == "B");
  }
  // ---- chon mang tu UI: noi ngay mang do
  {
    WifiMgr w;
    w.add("A", ""); w.add("B", "");
    CHECK(w.tick(0) == Act::Begin && w.target()->ssid == "A");
    w.onConnected(1000);
    CHECK(w.connectTo("A", 2000) && w.tick(2000) == Act::None && w.state() == WifiState::Connected);  // da noi: khong lam gi
    CHECK(!w.connectTo("zzz", 2000));
    CHECK(w.connectTo("B", 3000));
    CHECK(w.tick(3000) == Act::Disconnect);
    CHECK(w.tick(3001) == Act::Begin && w.target()->ssid == "B" && w.state() == WifiState::Connecting);
    w.setEnabled(false, 4000);
    CHECK(!w.connectTo("A", 4000));
  }
  // ---- chon lai mang da bi bo vi sai mat khau: duoc thu lai
  {
    WifiMgr w;
    w.add("A", "12345678");
    CHECK(w.tick(0) == Act::Begin);
    w.onDisconnected(15, 100); w.tick(2100); w.onDisconnected(15, 2200);
    CHECK(w.tick(2300) == Act::None && w.state() == WifiState::Failed);
    CHECK(w.connectTo("A", 3000));
    CHECK(w.tick(3000) == Act::Begin && w.target()->ssid == "A");
  }
  // ---- rev tang khi danh sach doi
  {
    WifiMgr w; uint32_t r0 = w.rev();
    w.add("A", ""); CHECK(w.rev() != r0);
    r0 = w.rev(); w.forget("zzz"); CHECK(w.rev() == r0);
    w.forget("A"); CHECK(w.rev() != r0);
  }
  if (g_fail) { std::printf("test_wifimgr: %d / %d THAT BAI\n", g_fail, g_checks); return 1; }
  std::printf("test_wifimgr: %d kiem tra DAT\n", g_checks);
  return 0;
}
