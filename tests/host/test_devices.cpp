#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>
#include "devices.h"

static int g_checks = 0;
#define CHECK(cond)                                                    \
  do {                                                                 \
    ++g_checks;                                                        \
    if (!(cond)) { std::printf("FAIL dong %d: %s\n", __LINE__, #cond); return 1; } \
  } while (0)

static void mac(uint8_t* m, int i) { for (int k = 0; k < 6; ++k) m[k] = (uint8_t)(0x10 * (k + 1) + i); }
static void lmk(uint8_t* l, int i) { for (int k = 0; k < 16; ++k) l[k] = (uint8_t)(k + i * 3); }

int main() {
  // --- so ---
  {
    DevStore s; CmdQueue cq; uint8_t m[6], l[16];
    CHECK(s.size() == 0 && s.nextNum() == 1);
    for (int i = 0; i < 7; ++i) { mac(m, i); lmk(l, i); CHECK(s.add(m, l, 0) == i); }
    CHECK(s.size() == 7);
    mac(m, 7); lmk(l, 7); CHECK(s.add(m, l, 0) == -1 && s.size() == 7);
    CHECK(s.at(2).num == 3 && s.at(2).ok);
    // quen giua -> nextNum lap cho trong
    CHECK(forgetDevice(s, cq, 2) && s.size() == 6 && s.nextNum() == 3);
    CHECK(!forgetDevice(s, cq, 6) && !forgetDevice(s, cq, -1));
    mac(m, 7); CHECK(s.add(m, l, 0) == 6 && s.at(6).num == 3 && s.nextNum() == 8);
    // them MAC da co: chi so cu, doi LMK, khong nhan doi
    mac(m, 4); uint8_t l2[16]; lmk(l2, 99);
    const int i4 = s.find(m);
    CHECK(i4 >= 0 && s.add(m, l2, 0) == i4 && s.size() == 7 && std::memcmp(s.at(i4).lmk, l2, 16) == 0);
    mac(m, 50); CHECK(s.find(m) == -1);
  }
  // --- offline 35 s, numFor, forgetDevice voi hang lenh ---
  {
    DevStore s; CmdQueue cq; uint8_t m[6], l[16];
    mac(m, 1); lmk(l, 1);
    const uint32_t t0 = 100000;
    CHECK(s.add(m, l, t0) == 0 && s.at(0).ok && s.at(0).lastSeen == t0);
    CHECK(!s.tickOffline(t0 + 34999) && s.at(0).ok);     // moi them khong offline som
    CHECK(s.tickOffline(t0 + 35000) && !s.at(0).ok);
    CHECK(!s.tickOffline(t0 + 40000));                    // da offline: khong bao lai
    CHECK(s.seen(0, t0 + 50000) && s.at(0).ok);           // false -> true
    CHECK(!s.seen(0, t0 + 50001) && !s.tickOffline(t0 + 50001 + 34999));
    CHECK(s.tickOffline(t0 + 50001 + 35000));
    CHECK(!s.seen(5, 0));
    // ghep lai MAC cu: ok lai, lastSeen moi, so cu
    CHECK(s.add(m, l, 777000) == 0 && s.at(0).ok && s.at(0).lastSeen == 777000 && s.size() == 1);
    CHECK(s.numFor(m) == 1);
    mac(m, 2); CHECK(s.numFor(m) == 2);
    // tran millis
    DevStore w; mac(m, 3);
    const uint32_t tw = 0xFFFFFF00u;
    w.add(m, l, tw);
    CHECK(!w.tickOffline(tw + 34999) && w.tickOffline(tw + 35000) && !w.at(0).ok);
    w.seen(0, 0xFFFFFFF0u);
    CHECK(!w.tickOffline(0xFFFFFFF0u + 34999) && w.tickOffline(0xFFFFFFF0u + 35000));
    // quen dong bo hang lenh: SET dang cho khong doi chu sang thiet bi khac
    DevStore f; CmdQueue q; CmdQueue::Out o;
    for (int i = 0; i < 4; ++i) { mac(m, i); f.add(m, l, 0); }
    q.send(3, true, 2, 0); q.send(1, true, 1, 0);
    CHECK(forgetDevice(f, q, 1));
    CHECK(!q.pending(1) && q.pending(2) && !q.pending(3));   // lenh cua 3 doi thanh 2, lenh cua 1 bi bo
    mac(m, 3); CHECK(f.find(m) == 2);
    CHECK(q.due(0, o) && o.dev == 2 && o.color == 2 && !q.due(0, o));
    CmdQueue::Out dummy; int fd; (void)dummy; (void)fd;
    DevStore full; for (int i = 0; i < 7; ++i) { mac(m, i); full.add(m, l, 0); }
    CHECK(full.full());
  }
  // --- blob ---
  {
    DevStore s; uint8_t m[6], l[16];
    for (int i = 0; i < 3; ++i) { mac(m, i); lmk(l, i); s.add(m, l, 0); }
    s.at(1).on = true; s.at(1).color = 5;
    const std::string b = s.blob();
    DevStore t;
    CHECK(t.load(b) && t.size() == 3);
    CHECK(t.at(1).on && t.at(1).color == 5 && t.at(1).num == 2);
    mac(m, 2); lmk(l, 2); CHECK(t.find(m) == 2 && std::memcmp(t.at(2).lmk, l, 16) == 0);
    CHECK(!t.at(0).ok && t.blob() == b);
    // hong
    for (size_t cut : {size_t(0), size_t(1), size_t(5), b.size() - 1, b.size() / 2}) {
      DevStore u; mac(m, 1); lmk(l, 1); u.add(m, l, 0);
      const bool r = u.load(b.substr(0, cut));
      CHECK(cut == 0 ? (r && u.size() == 0) : (!r && u.size() == 0));
    }
    for (size_t pos = 0; pos < b.size(); pos += 3) {
      std::string c = b; c[pos] = (char)(c[pos] ^ 0x5A);
      DevStore u; mac(m, 1); lmk(l, 1); u.add(m, l, 0);
      CHECK(!u.load(c) && u.size() == 0);
    }
    CHECK(!t.load(b + "x") && t.size() == 0);
    DevStore e; CHECK(e.load(e.blob()) && e.size() == 0);
  }
  // --- CmdQueue ---
  {
    CmdQueue q; CmdQueue::Out o; int d;
    const uint32_t t0 = 1000;
    const uint16_t seq = q.send(2, true, 4, t0);
    CHECK(q.pending(2));
    CHECK(q.due(t0, o) && o.dev == 2 && o.seq == seq && o.on && o.color == 4);  // lan dau ngay
    CHECK(!q.due(t0 + 299, o));
    int resends = 0;
    for (int k = 1; k <= 3; ++k) { CHECK(q.due(t0 + 300 * k, o) && o.seq == seq); ++resends; CHECK(!q.due(t0 + 300 * k + 299, o)); }
    CHECK(resends == 3);
    CHECK(!q.due(t0 + 1199, o) && !q.failed(d));
    CHECK(!q.due(t0 + 1200, o));          // het luot: khong gui nua
    CHECK(q.failed(d) && d == 2 && !q.failed(d) && !q.pending(2));
    // STATE dung seq
    const uint16_t s2 = q.send(1, false, 0, 5000);
    CHECK(q.due(5000, o));
    CHECK(!q.onState(1, (uint16_t)(s2 + 1), 5100) && q.pending(1));  // seq khac bo
    CHECK(!q.onState(0, s2, 5100) && q.pending(1));                   // sai thiet bi
    CHECK(q.onState(1, s2, 5100) && !q.pending(1));
    CHECK(!q.due(6000, o) && !q.failed(d));
    // thay lenh cu
    q.send(3, true, 1, 7000); const uint16_t s3 = q.send(3, false, 2, 7010);
    CHECK(q.due(7010, o) && o.seq == s3 && !o.on && !q.due(7010, o));
    // quen thiet bi: doi chi so
    q.send(5, true, 0, 8000); q.onForget(3);
    CHECK(!q.pending(3) && q.pending(4) && !q.pending(5));
    // tran millis
    CmdQueue w; const uint32_t tw = 0xFFFFFF00u;
    const uint16_t sw = w.send(0, true, 0, tw);
    CHECK(w.due(tw, o) && o.seq == sw);
    CHECK(!w.due(tw + 299, o));  // vuot qua 0
    CHECK(w.due(tw + 300, o));
    CHECK(w.due(tw + 600, o) && w.due(tw + 900, o));
    CHECK(!w.due(tw + 1199, o)); CHECK(!w.due(tw + 1200, o) && w.failed(d) && d == 0);
  }
  // --- PairWin ---
  {
    PairWin p; uint8_t m[6], pub[32] = {1, 2, 3};
    mac(m, 1);
    CHECK(!p.onReq(m, pub, 100) && !p.asking());  // dong: bo
    CHECK(!p.onReq(m, pub, 100, true) && !p.full());  // dong: khong bao day
    p.open(1000);
    CHECK(p.isOpen() && p.secondsLeft(1000) == 60 && p.secondsLeft(1000 + 42500) == 18);
    CHECK(p.onReq(m, pub, 2000) && p.asking() && std::memcmp(p.mac(), m, 6) == 0 && p.pub()[2] == 3);
    uint8_t m2[6]; mac(m2, 2);
    CHECK(!p.onReq(m2, pub, 2100) && std::memcmp(p.mac(), m, 6) == 0);  // dang hoi: bo yeu cau khac
    p.open(1500); CHECK(p.asking());  // open khi dang hoi: khong huy yeu cau
    p.accept(); CHECK(p.accepted() && !p.asking() && !p.isOpen());
    p.done(); CHECK(p.state() == PairWin::Closed);
    p.open(4000); CHECK(!p.onReq(m, pub, 4100, true) && p.full() && p.isOpen() && !p.asking());  // day 7: bo
    p.clearFull(); p.reject();
    p.open(5000); CHECK(!p.full()); p.onReq(m, pub, 5100); p.reject(); CHECK(p.state() == PairWin::Closed && !p.onReq(m, pub, 5200));
    p.open(10000); p.tick(10000 + 59999); CHECK(p.isOpen());
    p.tick(10000 + 60000); CHECK(!p.isOpen() && p.secondsLeft(70000) == 0);
    CHECK(!p.onReq(m, pub, 70001));
    p.open(20000); p.onReq(m, pub, 20500); p.tick(80000); CHECK(!p.asking());  // het gio khi dang hoi
    p.open(30000); CHECK(!p.onReq(m, pub, 30000 + 61000));   // REQ tre qua han
    // open() khi cua so da het gio ma tick chua chay: mo lai day du 60 s
    p.open(1000); p.open(70000); CHECK(p.isOpen() && p.secondsLeft(70000) == 60); p.reject();
    // tran millis
    p.open(0xFFFFFF00u); p.tick(0xFFFFFF00u + 59999u); CHECK(p.isOpen());
    p.tick(0xFFFFFF00u + 60000u); CHECK(!p.isOpen());
  }
  std::printf("test_devices: %d kiem tra DAT\n", g_checks);
  return 0;
}
