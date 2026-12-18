#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include "model.h"
#include "uiact.h"

static int g_checks = 0;
#define CHECK(cond)                                                    \
  do {                                                                 \
    ++g_checks;                                                        \
    if (!(cond)) {                                                     \
      std::printf("FAIL dong %d: %s\n", __LINE__, #cond);              \
      return 1;                                                        \
    }                                                                  \
  } while (0)

static Notification mk(const std::string& body = "x") {
  Notification n;
  n.app = "app"; n.sender = "ai"; n.body = body; n.at = 0; n.read = true;
  return n;
}

int main() {
  // --- mac dinh ---
  {
    Model m;
    CHECK(m.page == Page::Home && !m.inside && m.sel == 0 && !m.idle);
    CHECK(std::isnan(m.temp) && std::isnan(m.hum));
    CHECK(m.itemCount == 0 && m.lastInput == 0 && m.notes.empty());
    CHECK(m.cfg.brightness == 200 && m.cfg.idleSec == 60 && m.cfg.sound);
    CHECK(m.unread() == 0);
  }
  // --- chuyen trang vong tron ---
  {
    Model m;
    Page order[] = {Page::Home, Page::Weather, Page::Notify, Page::Devices, Page::Settings, Page::Home};
    for (int i = 1; i < 6; ++i) { m.press(Key::Down, 10 * i); CHECK(m.page == order[i]); }
    for (int i = 4; i >= 0; --i) { m.press(Key::Up, 100 + i); CHECK(m.page == order[i]); }
    m.press(Key::Up, 200);
    CHECK(m.page == Page::Settings);
    m.press(Key::Down, 201);
    CHECK(m.page == Page::Home);
  }
  // --- doi trang dat sel=0 ---
  {
    Model m;
    m.page = Page::Notify;
    m.press(Key::Ok, 2); m.itemCount = 5;
    m.press(Key::Down, 3); m.press(Key::Down, 4);
    CHECK(m.sel == 2);
    m.press(Key::Back, 5);
    CHECK(m.sel == 2 && !m.inside);        // Back giu sel
    m.press(Key::Down, 6);
    CHECK(m.page == Page::Devices && m.sel == 0);
  }
  // --- Ok / Back ---
  {
    Model m;
    m.press(Key::Ok, 1);                   // Trang chu khong co muc: OK khong vao
    CHECK(!m.inside && m.page == Page::Home);
    m.press(Key::Down, 2); m.press(Key::Ok, 2);
    CHECK(!m.inside && m.page == Page::Weather);  // Thoi tiet cung vay
    m.press(Key::Down, 2); m.press(Key::Down, 2); m.press(Key::Ok, 2);
    CHECK(m.inside && m.page == Page::Devices);
    m.press(Key::Ok, 2);                   // Ok khi inside (Thiet bi): Model khong doi
    CHECK(m.inside && m.sel == 0 && m.page == Page::Devices);
    m.press(Key::Back, 3);
    m.page = Page::Home;
    CHECK(!m.inside);
    m.press(Key::Down, 4); m.press(Key::Down, 5);
    CHECK(m.page == Page::Notify);
    m.press(Key::Back, 6);                 // ngoai: ve Home
    CHECK(m.page == Page::Home && !m.inside && m.sel == 0);
    for (int i = 0; i < 50; ++i) m.press(Key::Back, 10 + i);   // Back lap lai o Home
    CHECK(m.page == Page::Home && !m.inside && m.sel == 0);
  }
  // --- trong danh sach: vong lap trong [0, itemCount-1] ---
  {
    Model m;
    m.page = Page::Devices;
    m.press(Key::Ok, 2);
    CHECK(m.inside);
    for (int i = 0; i < 10; ++i) m.press(Key::Down, 3 + i);
    CHECK(m.sel == 0);                     // itemCount 0
    for (int i = 0; i < 10; ++i) m.press(Key::Up, 20 + i);
    CHECK(m.sel == 0);
    m.itemCount = 3;
    m.press(Key::Down, 40); m.press(Key::Down, 41);
    CHECK(m.sel == 2);
    m.press(Key::Down, 42);                // cuoi danh sach: vong ve dau
    CHECK(m.sel == 0);
    m.press(Key::Up, 60);                  // dau danh sach: vong xuong cuoi
    CHECK(m.sel == 2);
    m.press(Key::Up, 61);
    CHECK(m.sel == 1);
    for (int i = 0; i < 10; ++i) m.press(Key::Down, 70 + i);  // 10 buoc tren 3 muc
    CHECK(m.sel == 2);
    m.press(Key::Down, 80);
    CHECK(m.sel == 0);
    m.itemCount = -4;                      // gia tri xau
    m.press(Key::Down, 90);
    CHECK(m.sel == 0);
    m.itemCount = 5; m.press(Key::Down, 91); m.press(Key::Down, 92);
    CHECK(m.sel == 2);
    m.itemCount = 1; m.press(Key::Up, 93);   // itemCount nho di: sel van hop le sau phim
    CHECK(m.sel >= 0 && m.sel <= 0);
    CHECK(m.page == Page::Devices && m.inside);
  }
  // --- lastInput va idle ---
  {
    Model m;
    m.press(Key::Down, 500);
    CHECK(m.lastInput == 500);
    m.idle = true;
    m.press(Key::Down, 900);               // phim dau chi bo idle
    CHECK(!m.idle && m.page == Page::Weather && !m.inside && m.sel == 0 && m.lastInput == 900);
    m.page = Page::Notify;
    m.press(Key::Ok, 901); m.itemCount = 4; m.press(Key::Down, 902);
    CHECK(m.inside && m.sel == 1);
    m.idle = true;
    m.press(Key::Back, 1000);              // Back cung chi bo idle
    CHECK(!m.idle && m.inside && m.sel == 1 && m.page == Page::Notify);
    m.idle = true;
    m.press(Key::Ok, 1001);
    CHECK(!m.idle && m.inside && m.sel == 1);
    m.press(Key::Back, 1002);
    CHECK(!m.inside && m.sel == 1);
  }
  // --- tick ---
  {
    Model m;                               // idleSec 60
    m.press(Key::Down, 1000);
    m.tick(1000 + 59999); CHECK(!m.idle);
    m.tick(1000 + 60000); CHECK(m.idle);
    m.press(Key::Down, 70000);
    CHECK(!m.idle);
    m.tick(70000); CHECK(!m.idle);
    Model z; z.cfg.idleSec = 0;
    z.tick(0xFFFFFFFFu); CHECK(!z.idle);
    z.tick(5); CHECK(!z.idle);
  }
  // --- tick qua tran 32 bit ---
  {
    Model m;
    m.cfg.idleSec = 10;
    m.press(Key::Down, 0xFFFFFFFFu - 4999);     // 5 s truoc khi tran
    m.tick(0xFFFFFFFFu); CHECK(!m.idle);
    m.tick(0); CHECK(!m.idle);                  // 5000 ms troi qua
    m.tick(4999); CHECK(!m.idle);               // 9999 ms
    m.tick(5000); CHECK(m.idle);                // 10000 ms
    Model k;
    k.cfg.idleSec = 10;
    k.press(Key::Down, 0xFFFFFFF0u);
    k.tick(100); CHECK(!k.idle);
    k.tick(0xFFFFFFF0u + 10000u); CHECK(k.idle);
  }
  // --- addNote ---
  {
    Model m;
    for (int i = 0; i < 25; ++i) {
      Notification n = mk("n" + std::to_string(i));
      m.addNote(n, 100 + i);
    }
    CHECK(m.notes.size() == 20);
    CHECK(m.unread() == 20);
    CHECK(m.notes.front().body == "n24");
    CHECK(m.notes.back().body == "n5");
    CHECK(m.page == Page::Notify && !m.inside && m.sel == 0 && !m.idle);
    CHECK(m.lastInput == 124);
  }
  {
    Model m;
    m.page = Page::Devices; m.press(Key::Ok, 2); m.itemCount = 5; m.press(Key::Down, 3);
    m.idle = true;
    m.addNote(mk(), 5000);
    CHECK(m.page == Page::Notify && !m.inside && m.sel == 0 && !m.idle && m.lastInput == 5000);
    m.notes[0].read = true;
    CHECK(m.unread() == 0);
    m.addNote(mk(), 5001);
    CHECK(m.unread() == 1);
  }
  // --- addNote loc chu va gioi han byte ---
  {
    Model m;
    Notification n;
    n.app = std::string(100, 'a');
    n.sender = std::string(100, 'b');
    n.body = std::string(2000, 'c');
    n.read = true;
    m.addNote(n, 1);
    CHECK(m.notes[0].app.size() == 32);
    CHECK(m.notes[0].sender.size() == 64);
    CHECK(m.notes[0].body.size() == 1024);
    CHECK(!m.notes[0].read);
    Notification v;
    v.app = "Zalo 🌿"; v.sender = "e\xCC\x82\xCC\x81"; v.body = "Chào 🌿 bạn";
    m.addNote(v, 2);
    CHECK(m.notes[0].app == "Zalo");
    CHECK(m.notes[0].sender == "ế");
    CHECK(m.notes[0].body == "Chào bạn");
  }
  // --- mac dinh cua truong chi tiet va moi truong (Task 5) ---
  {
    Model m;
    CHECK(!m.detail && m.scroll == 0 && m.scrollMax == 0);
    CHECK(m.env.minutes == -1 && !m.env.wifi && m.env.bars == 0 && m.env.date.empty());
    CHECK(!m.env.wx.valid && m.env.devs.empty());
  }
  // --- chi tiet thong bao: Ok mo, danh dau da doc, cuon 2 dong, chuyen thong bao, Back ---
  {
    Model m;
    for (int i = 0; i < 3; ++i) m.addNote(mk("n" + std::to_string(i)), 10 + i);
    for (auto& n : m.notes) n.read = false;
    CHECK(m.unread() == 3);
    m.press(Key::Ok, 20);                       // vao danh sach (inside)
    CHECK(m.inside && !m.detail);
    m.itemCount = 3;
    m.press(Key::Down, 21);                     // sel = 1
    m.press(Key::Ok, 22);                       // mo chi tiet muc 1
    CHECK(m.detail && m.sel == 1 && m.scroll == 0 && m.notes[1].read && m.unread() == 2);
    m.scrollMax = 5;                            // UI do duoc 5 dong cuon duoc
    m.press(Key::Down, 23); CHECK(m.scroll == 2 && m.sel == 1);
    m.press(Key::Down, 24); CHECK(m.scroll == 4);
    m.press(Key::Down, 25); CHECK(m.scroll == 5);   // kep o scrollMax
    m.press(Key::Down, 26);                          // het cuon: sang thong bao ke
    CHECK(m.sel == 2 && m.scroll == 0 && m.detail && m.notes[2].read && m.unread() == 1);
    m.scrollMax = 0;                                 // UI do lai cho thong bao moi: khong cuon duoc
    m.press(Key::Down, 27); CHECK(m.sel == 0 && m.scroll == 0 && m.detail);   // het thong bao: vong ve thong bao dau
    m.press(Key::Up, 28); CHECK(m.sel == 2 && m.detail);   // dau: vong ve thong bao cuoi
    m.press(Key::Up, 28);                            // scroll == 0 nen sang thong bao truoc
    CHECK(m.sel == 1 && m.scroll == 0 && m.detail);
    m.scrollMax = 3;
    m.press(Key::Down, 29); m.press(Key::Down, 30);  // scroll 2 roi 3
    CHECK(m.scroll == 3);
    m.press(Key::Up, 31); CHECK(m.scroll == 1);
    m.press(Key::Up, 32); CHECK(m.scroll == 0);
    m.press(Key::Back, 33);                          // Back ra danh sach, van o trong
    CHECK(m.inside && !m.detail && m.page == Page::Notify && m.sel == 1);
    m.press(Key::Back, 34);
    CHECK(!m.inside && !m.detail);
  }
  // --- Ok o trang khac hoac danh sach rong khong mo chi tiet; addNote dong chi tiet ---
  {
    Model m;
    m.press(Key::Ok, 1); m.press(Key::Ok, 2);
    CHECK(!m.inside && !m.detail);                   // Trang chu: OK khong vao
    Model e;
    e.press(Key::Down, 1); e.press(Key::Down, 2);    // Notify
    e.press(Key::Ok, 3); e.press(Key::Ok, 4);
    CHECK(e.inside && !e.detail);                    // khong co thong bao nao
    Model a;
    a.addNote(mk(), 1); a.press(Key::Ok, 2); a.press(Key::Ok, 3);
    CHECK(a.detail);
    a.scroll = 2;
    a.addNote(mk(), 4);
    CHECK(!a.detail && a.scroll == 0 && !a.inside && a.sel == 0);
  }
  // --- chuoi phim ngau nhien: luon hop le ---
  {
    Model m;
    uint32_t seed = 12345, now = 0xFFFFF000u;
    for (int i = 0; i < 20000; ++i) {
      seed = seed * 1664525u + 1013904223u;
      int r = (seed >> 16) % 7;
      now += (seed >> 8) % 300;
      if (r < 4) m.press(static_cast<Key>(r), now);
      else if (r == 4) { m.itemCount = static_cast<int>((seed >> 20) % 6) - 1; m.scrollMax = static_cast<int>((seed >> 12) % 7); }
      else if (r == 5) m.addNote(mk(), now);
      else m.tick(now);
      CHECK(static_cast<int>(m.page) >= 0 && static_cast<int>(m.page) <= 4);
      CHECK(m.sel >= 0);
      CHECK(m.notes.size() <= 20);
      CHECK(m.scroll >= 0 && m.scrollMax >= 0);
      CHECK(!m.detail || (m.inside && m.page == Page::Notify));
    }
  }
  // --- Cai dat > Wi-Fi ---
  {
    Model m;
    m.page = Page::Settings; m.env.nets = {"Dog", "402"};
    m.press(Key::Ok, 1);                       // vao Cai dat
    m.itemCount = 5;
    m.press(Key::Down, 2);
    CHECK(m.sel == 1 && m.sub == 0);
    m.press(Key::Ok, 3);                       // vao Wi-Fi
    CHECK(m.sub == 1 && m.sel == 0 && m.inside);
    m.itemCount = 1 + (int)m.env.nets.size();
    CHECK(m.cfg.wifi);
    m.press(Key::Ok, 4);                       // Bat/tat: doi cfg.wifi + viec SetWifi cho app.cpp
    CHECK(!m.cfg.wifi && m.act.kind == UiAct::SetWifi);
    m.act = UiAct();
    m.press(Key::Ok, 5);
    CHECK(m.cfg.wifi && m.act.kind == UiAct::SetWifi);
    m.act = UiAct();
    for (int i = 0; i < 5; ++i) m.press(Key::Down, 10 + i);   // di qua du muc, ket o cuoi
    CHECK(m.sel == 2);
    m.press(Key::Up, 20);
    CHECK(m.sel == 1);
    m.press(Key::Ok, 21);                      // Ok tren mang: mo the Noi / Quen, mac dinh Noi
    CHECK(m.confirm && m.confirmSel == 0 && m.act.kind == UiAct::None && m.sub == 1);
    m.press(Key::Ok, 22);                      // Noi
    CHECK(!m.confirm && m.act.kind == UiAct::Connect && m.act.ssid == "Dog");
    m.act = UiAct();
    m.press(Key::Ok, 23); m.press(Key::Down, 24); CHECK(m.confirmSel == 1);
    m.press(Key::Down, 25); CHECK(m.confirmSel == 0);   // Up/Down doi qua lai giua hai nut
    m.press(Key::Down, 26);
    m.press(Key::Ok, 27);                      // Quen
    CHECK(!m.confirm && m.act.kind == UiAct::Forget && m.act.ssid == "Dog" && m.sel == 1);
    m.act = UiAct();
    // giu OK khi the dang mo: chi dong the, giu sel, khong lam gi
    m.press(Key::Down, 30); CHECK(m.sel == 2);
    m.press(Key::Ok, 31); CHECK(m.confirm);
    m.press(Key::Back, 32);
    CHECK(!m.confirm && m.sub == 1 && m.inside && m.sel == 2 && m.act.kind == UiAct::None);
    // giu OK tren mot dong mang (the dong): ve Cai dat, con tro o muc Wi-Fi
    m.press(Key::Back, 33);
    CHECK(m.sub == 0 && m.inside && m.page == Page::Settings && m.sel == 1 && !m.confirm);
    m.press(Key::Back, 34);
    CHECK(!m.inside);
  }
  {  // giu OK o dong "Bat/tat" cung ve Cai dat
    Model m;
    m.page = Page::Settings; m.env.nets = {"Dog"};
    m.press(Key::Ok, 1); m.itemCount = 5; m.press(Key::Down, 2); m.press(Key::Ok, 3);
    CHECK(m.sub == 1 && m.sel == 0);
    m.press(Key::Back, 4);
    CHECK(m.sub == 0 && m.inside && m.sel == 1);
  }
  {  // khong co mang: giu OK o trang con ve Cai dat ngay; Ok o muc Cai dat khac khong vao Wi-Fi
    Model m;
    m.page = Page::Settings; m.press(Key::Ok, 1); m.itemCount = 5;
    m.press(Key::Ok, 2);
    CHECK(m.sub == 0 && m.act.kind == UiAct::None);
    m.press(Key::Down, 3); m.press(Key::Ok, 4); m.itemCount = 1;
    m.press(Key::Back, 5);
    CHECK(m.sub == 0 && m.inside);
  }
  {  // UiAct mang SSID: forget SSID da bi go giua chung thi khong lam gi; hai phim cung vong deu co hieu luc
    Model m; WifiMgr w;
    w.add("Dog", ""); w.add("402", ""); w.add("Lab", "");
    syncNets(m, w);
    CHECK(m.env.nets.size() == 3 && m.env.nets[1] == "402");
    m.page = Page::Settings; m.inside = true; m.sub = 1; m.sel = 2;   // "402"
    m.press(Key::Ok, 1); m.press(Key::Down, 2);                         // the "402", chon Quen
    CHECK(m.confirm && m.confirmSel == 1);
    w.forget("402");                                                    // PC go truoc khi bam Co
    m.press(Key::Ok, 3);
    CHECK(m.act.kind == UiAct::Forget && m.act.ssid == "402");
    CHECK(!applyUiAct(m, w, 4) && m.act.kind == UiAct::None);
    CHECK(w.nets().size() == 2 && w.nets()[0].ssid == "Dog" && w.nets()[1].ssid == "Lab");   // khong xoa nham mang khac
    // chi so doi (them 6 mang, mang cu bi day ra) van nham dung ten
    syncNets(m, w);
    CHECK(m.env.nets.size() == 2);
    // hai phim trong mot vong: moi phim goi applyUiAct ngay sau press
    Model k; WifiMgr w2;
    w2.add("A", ""); w2.add("B", ""); w2.add("C", "");
    syncNets(k, w2);
    k.page = Page::Settings; k.inside = true; k.sub = 1; k.sel = 1; k.itemCount = 4;
    k.press(Key::Ok, 10); k.press(Key::Down, 11);        // quen "A": chon Quen
    k.press(Key::Ok, 12);
    CHECK(!applyUiAct(k, w2, 12));
    CHECK(w2.nets().size() == 2 && w2.nets()[0].ssid == "B");
    syncNets(k, w2);
    k.sel = 0;
    k.press(Key::Ok, 13);                                // tat Wi-Fi
    CHECK(applyUiAct(k, w2, 13) && !w2.enabled() && !k.cfg.wifi);
    k.press(Key::Down, 14); k.press(Key::Ok, 15);        // mo the "B", Noi (Wi-Fi dang tat: WifiMgr khong dap)
    k.press(Key::Ok, 15);
    CHECK(k.act.kind == UiAct::Connect && !applyUiAct(k, w2, 15) && k.act.kind == UiAct::None && w2.state() == WifiState::Off);
    k.sel = 0; k.press(Key::Ok, 16);
    CHECK(applyUiAct(k, w2, 16) && w2.enabled() && k.cfg.wifi);
  }
  {  // du lieu thoi tiet cu: > 30 phut (can ca gio hien tai lan gio luc lay)
    Env e;
    e.wifi = true;
    e.wx.valid = true; e.wx.updated = "09:30"; e.wx.fetchedAt = 1800000000u; e.epoch = 1800000000u + 1800;
    CHECK(!wxStale(e));
    e.epoch += 1; CHECK(wxStale(e));
    e.epoch = 0; CHECK(!wxStale(e));
    e.epoch = 1800000000u + 3600; e.wx.fetchedAt = 0; CHECK(!wxStale(e));
    e.wx.fetchedAt = 1800000000u; e.wx.valid = false; CHECK(!wxStale(e));
    e.wx.valid = true; e.epoch = 1800000000u - 5; CHECK(!wxStale(e));
  }
  {  // Wi-Fi rot: du lieu con moi van hien "Cap nhat" (co gio luc lay); khong co gio luc lay thi khong hien
    Env e;
    e.wx.valid = true; e.wx.updated = "09:30"; e.wx.fetchedAt = 1800000000u; e.epoch = 1800000000u + 60;
    e.wifi = false; CHECK(wxStale(e));
    e.wifi = true;  CHECK(!wxStale(e));
    e.wifi = false; e.wx.updated.clear(); CHECK(!wxStale(e));
    e.wx.updated = "09:30"; e.wx.valid = false; CHECK(!wxStale(e));
  }
  {  // the Noi/Quen gan vao SSID da mo: danh sach doi duoi sel thi dong the, khong Quen nham mang
    Model m;
    m.page = Page::Settings; m.inside = true; m.sub = 1; m.itemCount = 4;
    m.env.nets = {"Dog", "402", "Lab"};
    m.sel = 2;                                                     // "402"
    m.press(Key::Ok, 1);
    CHECK(m.confirm && m.confirmSsid == "402" && m.confirmSel == 0 && m.sel == 2);
    m.press(Key::Down, 2); CHECK(m.confirmSel == 1 && m.sel == 2 && m.confirm);   // Up/Down doi nut, sel giu nguyen
    m.press(Key::Up, 3);   CHECK(m.confirmSel == 0 && m.sel == 2 && m.confirm);
    m.press(Key::Down, 4); CHECK(m.confirmSel == 1 && m.sel == 2);                // dang o "Quen"
    // PC/USB quen "Dog": danh sach doi, sel=2 gio tro vao "Lab". Vong uiSync phai dong the.
    m.env.nets = {"402", "Lab"};
    m.checkConfirm();
    CHECK(!m.confirm && m.sel == 2 && m.sub == 1 && m.inside);
    m.press(Key::Ok, 5);                                           // mo lai the cho "Lab" (Noi mac dinh), khong phat viec
    CHECK(m.act.kind == UiAct::None && m.confirm && m.confirmSsid == "Lab" && m.confirmSel == 0);
    m.checkConfirm(); CHECK(m.confirm);                            // van dung mang: khong dong nham
    m.press(Key::Back, 6);
    CHECK(!m.confirm && m.act.kind == UiAct::None);
  }
  {  // danh sach doi NGAY TRUOC khi bam Quen (chua kip uiSync): Ok van khong Quen "Lab"
    Model m;
    m.page = Page::Settings; m.inside = true; m.sub = 1; m.itemCount = 4;
    m.env.nets = {"Dog", "402", "Lab"};
    m.sel = 2;
    m.press(Key::Ok, 1); m.press(Key::Down, 2);                    // "402", chon Quen
    CHECK(m.confirm && m.confirmSel == 1);
    m.env.nets = {"402", "Lab"};                                   // sel=2 gio la "Lab"
    m.press(Key::Ok, 3);
    CHECK(m.act.kind == UiAct::None && !m.confirm && m.sel == 2);
  }
  {  // nhieu lan doi danh sach nhung mang van la "402" o cung sel: the van mo
    Model m;
    m.page = Page::Settings; m.inside = true; m.sub = 1; m.itemCount = 4;
    m.env.nets = {"Dog", "402", "Lab"};
    m.sel = 2;
    m.press(Key::Ok, 1);
    m.env.nets = {"Dog", "402", "Lab"};                            // doi nhung khong doi thu tu
    m.checkConfirm(); CHECK(m.confirm);
    m.env.nets = {"Lab", "402"};                                   // "402" dich ve sel=2 (sel-1=1): doi chi so, van la "402"
    m.checkConfirm(); CHECK(m.confirm && m.confirmSsid == "402");
    m.sel = 1; m.env.nets = {"Lab", "402"};                        // sel=1 tro vao "Lab": dong the
    m.checkConfirm(); CHECK(!m.confirm);
    m.env.nets = {"Lab"};                                          // sel ra ngoai danh sach
    m.checkConfirm(); CHECK(!m.confirm);
  }
  // --- Cai dat > Anh tu dien thoai (BLE) ---
  {
    Model m;
    m.page = Page::Settings;
    m.press(Key::Ok, 1); m.itemCount = 5;            // vao Cai dat
    m.press(Key::Down, 2); m.press(Key::Down, 3);    // muc 2: Anh tu dien thoai
    CHECK(m.sel == 2 && m.sub == 0 && m.act.kind == UiAct::None);
    m.press(Key::Ok, 4);
    CHECK(m.sub == 2 && m.inside && m.act.kind == UiAct::BleOn);
    m.act = UiAct(); m.itemCount = 1;
    m.press(Key::Up, 5); m.press(Key::Down, 6); m.press(Key::Ok, 7);   // khong lam gi
    CHECK(m.sub == 2 && m.sel == 0 && m.act.kind == UiAct::None && m.inside);
    m.press(Key::Back, 8);
    CHECK(m.sub == 0 && m.inside && m.sel == 2 && m.act.kind == UiAct::BleOff);
    m.act = UiAct();
    m.press(Key::Back, 9);                           // ra khoi Cai dat khong phat BleOff nua
    CHECK(!m.inside && m.act.kind == UiAct::None);
  }
  {  // dang co ket noi BLE thi khong vao man cho; het ket noi thi vao lai nhu thuong
    Model m;
    m.page = Page::Settings; m.inside = true; m.sub = 2; m.lastInput = 0;
    for (BleState s : {BleState::Connected, BleState::Receiving}) {
      m.env.ble.state = s;
      m.tick(10 * 60 * 1000); CHECK(!m.idle);
      m.tick(20 * 60 * 1000); CHECK(!m.idle);
    }
    m.env.ble.state = BleState::Pairing;             // dang ghep: khong vao man cho (tat BLE giua chung)
    m.tick(30 * 60 * 1000); CHECK(!m.idle);
    m.env.ble.state = BleState::Waiting; m.env.ble.connected = true;   // da noi, chua ghep xong
    m.tick(40 * 60 * 1000); CHECK(!m.idle);
    m.env.ble.connected = false;                     // het ket noi: tinh gio ranh lai tu luc nay
    m.tick(40 * 60 * 1000 + 100); CHECK(!m.idle);
    m.tick(40 * 60 * 1000 + 60100); CHECK(m.idle);
  }
  // --- thiet bi: danh sach + dong ghep, chi tiet, quen, hoi ghep ---
  {
    Model m;
    for (int i = 0; i < 2; ++i) { Device d; d.name = "Den"; d.idx = 10 + i; d.src = 0; d.color = 6; m.env.devs.push_back(d); }
    m.page = Page::Devices;
    m.itemCount = 3;
    m.press(Key::Ok, 1); CHECK(m.inside);
    m.press(Key::Up, 2); CHECK(m.sel == 2);   // vong: len o dau -> dong "Ghep thiet bi moi"
    m.press(Key::Down, 3); CHECK(m.sel == 0);
    m.press(Key::Down, 4); m.press(Key::Down, 5); CHECK(m.sel == 2);
    m.press(Key::Ok, 6);
    CHECK(m.act.kind == UiAct::DevPairOpen); m.act = UiAct();
    m.sel = 1; m.press(Key::Ok, 7);
    CHECK(m.sub == 3 && m.devSel == 1 && m.sel == 0 && m.act.kind == UiAct::None);
    m.itemCount = 3; m.press(Key::Up, 8); CHECK(m.sel == 2);  // chi tiet co 3 muc, vong lap
    m.press(Key::Down, 9); CHECK(m.sel == 0);
    m.press(Key::Ok, 10);
    CHECK(m.act.kind == UiAct::DevToggle && m.act.dev == 11 && m.act.arg == 1 && m.act.src == 0); m.act = UiAct();
    m.sel = 1; m.press(Key::Ok, 11);
    CHECK(m.act.kind == UiAct::DevColor && m.act.dev == 11 && m.act.arg == 0); m.act = UiAct();  // 6 -> 0
    m.sel = 2; m.press(Key::Ok, 12);
    CHECK(m.confirm && m.confirmSel == 0 && m.act.kind == UiAct::None);
    m.press(Key::Ok, 13);  // mac dinh Huy
    CHECK(!m.confirm && m.act.kind == UiAct::None && m.sub == 3);
    m.press(Key::Ok, 14); m.press(Key::Down, 15); CHECK(m.confirmSel == 1);
    m.press(Key::Ok, 16);
    CHECK(m.act.kind == UiAct::DevForget && m.act.dev == 11 && !m.confirm && m.sub == 0 && m.sel == 1); m.act = UiAct();
    m.press(Key::Ok, 17); m.sel = 2; m.press(Key::Ok, 18); CHECK(m.confirm);
    m.press(Key::Back, 19); CHECK(!m.confirm && m.sub == 3);   // Back dong the
    m.press(Key::Back, 20); CHECK(m.sub == 0 && m.inside && m.sel == 1);   // Back thoat chi tiet
    m.press(Key::Back, 21); CHECK(!m.inside);
    // thiet bi bi quen khi dang xem chi tiet: ve danh sach
    m.press(Key::Ok, 22); m.sel = 1; m.press(Key::Ok, 23); CHECK(m.sub == 3);
    m.env.devs.pop_back(); m.checkConfirm(); CHECK(m.sub == 0 && !m.confirm);
    // hoi ghep: chi OK / Back
    m.pairNum = 3;
    m.press(Key::Down, 30); CHECK(m.act.kind == UiAct::None && m.page == Page::Devices);
    m.press(Key::Ok, 31); CHECK(m.act.kind == UiAct::DevPairAccept); m.act = UiAct();
    m.press(Key::Back, 32); CHECK(m.act.kind == UiAct::DevPairReject && m.inside); m.act = UiAct();
    m.pairNum = 0;
    // cua so ghep mo: OK khong mo lai, Back bo cho
    m.sub = 0; m.sel = 1; m.pairOpen = true;
    m.press(Key::Ok, 40); CHECK(m.act.kind == UiAct::None);
    m.press(Key::Back, 41); CHECK(m.act.kind == UiAct::DevPairReject && m.inside);
  }
  std::printf("test_model: %d kiem tra DAT\n", g_checks);
  return 0;
}
