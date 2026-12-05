#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include "model.h"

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
    m.press(Key::Down, 1);
    m.press(Key::Ok, 2); m.itemCount = 5;
    m.press(Key::Down, 3); m.press(Key::Down, 4);
    CHECK(m.sel == 2);
    m.press(Key::Back, 5);
    CHECK(m.sel == 2 && !m.inside);        // Back giu sel
    m.press(Key::Down, 6);
    CHECK(m.page == Page::Notify && m.sel == 0);
  }
  // --- Ok / Back ---
  {
    Model m;
    m.press(Key::Ok, 1);
    CHECK(m.inside);
    m.press(Key::Ok, 2);                   // Ok khi inside: Model khong doi
    CHECK(m.inside && m.sel == 0 && m.page == Page::Home);
    m.press(Key::Back, 3);
    CHECK(!m.inside && m.page == Page::Home);
    m.press(Key::Down, 4); m.press(Key::Down, 5);
    CHECK(m.page == Page::Notify);
    m.press(Key::Back, 6);                 // ngoai: ve Home
    CHECK(m.page == Page::Home && !m.inside && m.sel == 0);
    for (int i = 0; i < 50; ++i) m.press(Key::Back, 10 + i);   // Back lap lai o Home
    CHECK(m.page == Page::Home && !m.inside && m.sel == 0);
  }
  // --- trong danh sach: ket [0, itemCount-1] ---
  {
    Model m;
    m.press(Key::Down, 1);
    m.press(Key::Ok, 2);
    CHECK(m.inside);
    for (int i = 0; i < 10; ++i) m.press(Key::Down, 3 + i);
    CHECK(m.sel == 0);                     // itemCount 0
    for (int i = 0; i < 10; ++i) m.press(Key::Up, 20 + i);
    CHECK(m.sel == 0);
    m.itemCount = 3;
    for (int i = 0; i < 10; ++i) m.press(Key::Down, 40 + i);
    CHECK(m.sel == 2);
    m.press(Key::Up, 60);
    CHECK(m.sel == 1);
    for (int i = 0; i < 10; ++i) m.press(Key::Up, 70 + i);
    CHECK(m.sel == 0);
    m.itemCount = -4;                      // gia tri xau
    m.press(Key::Down, 90);
    CHECK(m.sel == 0);
    m.itemCount = 5; m.press(Key::Down, 91); m.press(Key::Down, 92);
    CHECK(m.sel == 2);
    m.itemCount = 1; m.press(Key::Up, 93);   // itemCount nho di: sel van hop le sau phim
    CHECK(m.sel >= 0 && m.sel <= 0);
    CHECK(m.page == Page::Weather && m.inside);
  }
  // --- lastInput va idle ---
  {
    Model m;
    m.press(Key::Down, 500);
    CHECK(m.lastInput == 500);
    m.idle = true;
    m.press(Key::Down, 900);               // phim dau chi bo idle
    CHECK(!m.idle && m.page == Page::Weather && !m.inside && m.sel == 0 && m.lastInput == 900);
    m.press(Key::Ok, 901); m.itemCount = 4; m.press(Key::Down, 902);
    CHECK(m.inside && m.sel == 1);
    m.idle = true;
    m.press(Key::Back, 1000);              // Back cung chi bo idle
    CHECK(!m.idle && m.inside && m.sel == 1 && m.page == Page::Weather);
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
    m.press(Key::Down, 1); m.press(Key::Ok, 2); m.itemCount = 5; m.press(Key::Down, 3);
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
  // --- chuoi phim ngau nhien: luon hop le ---
  {
    Model m;
    uint32_t seed = 12345, now = 0xFFFFF000u;
    for (int i = 0; i < 20000; ++i) {
      seed = seed * 1664525u + 1013904223u;
      int r = (seed >> 16) % 7;
      now += (seed >> 8) % 300;
      if (r < 4) m.press(static_cast<Key>(r), now);
      else if (r == 4) m.itemCount = static_cast<int>((seed >> 20) % 6) - 1;
      else if (r == 5) m.addNote(mk(), now);
      else m.tick(now);
      CHECK(static_cast<int>(m.page) >= 0 && static_cast<int>(m.page) <= 4);
      CHECK(m.sel >= 0);
      CHECK(m.notes.size() <= 20);
    }
  }
  std::printf("test_model: %d kiem tra DAT\n", g_checks);
  return 0;
}
