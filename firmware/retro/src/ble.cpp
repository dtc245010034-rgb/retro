#ifdef ARDUINO
#include "ble.h"
#include <Arduino.h>
#include <BLE.h>
#include <esp_heap_caps.h>
#include <atomic>
#include <vector>
#include "blelink.h"

static const BLEUUID kSvc("7e1a0001-5c3b-4e6a-9a59-2f1c0d0e0a01");
static const BLEUUID kRx("7e1a0002-5c3b-4e6a-9a59-2f1c0d0e0a01");
static const BLEUUID kTx("7e1a0003-5c3b-4e6a-9a59-2f1c0d0e0a01");

static constexpr uint32_t kNeedFree = (46 + 40 + 8) * 1024;  // BLE ~46 KB + LVGL/anh ~40 KB + du 8 KB
static constexpr uint32_t kNeedBlock = 32 * 1024;
static constexpr uint32_t kIdleOffMs = 120000;  // khong ket noi va khong lenh: tu tat
static constexpr uint32_t kPollMs = 100;        // chu ky do ket noi / xac thuc / quang ba
static constexpr size_t kPerLoop = 4096;        // byte lay toi da moi vong: du mot dong 2048 byte tron ven (chunk ~1,4 KB/dong)
static constexpr uint16_t kNone = 0xFFFF;

static bool g_on = false;
static BLEServer g_srv;
static BLECharacteristic g_tx;
static LineReader g_rd;
static uint32_t g_activity = 0, g_poll = 0, g_seenDisc = 0, g_seenRx = 0;
static size_t g_conns = 0;
static bool g_authed = false;

static ByteRing g_ring(8192);  // ghi trong callback BLE, doc trong loop (chua ~5 dong chunk khi pipeline 4)
// Trang thai do callback dat
static std::atomic<uint32_t> g_discSeq{0}, g_rxSeq{0};
static std::atomic<uint16_t> g_newest{kNone};
static std::atomic<uint16_t> g_lastWriter{kNone};   // ket noi vua ghi byte vao hang doi (chi ket noi da xac thuc)
static std::atomic<uint16_t> g_sessConn{kNone};     // ket noi da gui img_begin cua phien BLE dang giu
static std::atomic<bool> g_sessDropped{false}, g_writerDropped{false};
static std::vector<uint16_t> g_tuned;               // ket noi da xin tham so nhanh (chi bleLoop dung)
static std::atomic<bool> g_pairing{false};
static std::atomic<uint32_t> g_passkey{0};

bool bleActive() { return g_on; }
bool blePending() { return g_on && g_ring.size() > 0; }

bool bleStart() {
  if (g_on) return true;
  const uint32_t fr = esp_get_free_heap_size();
  const uint32_t blk = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  if (fr < kNeedFree || blk < kNeedBlock) return false;
  g_ring.clear(); g_discSeq = 0; g_rxSeq = 0; g_newest = kNone;
  g_lastWriter = kNone; g_sessConn = kNone; g_sessDropped = false; g_writerDropped = false; g_tuned.clear();
  g_pairing = false; g_passkey = 0;
  g_rd = LineReader();
  if (!BLE.begin("Retro")) { BLE.end(false); return false; }
  BLESecurity sec = BLE.getSecurity();
  sec.setRandomPassKey();
  sec.regenPassKeyOnConnect(true);
  sec.setIOCapability(BLEIOCapability::DisplayOnly);
  sec.setAuthenticationMode(true, true, true);  // bond, MITM, secure connections
  sec.onPassKeyDisplay([](const BLEConnInfo&, uint32_t pk) {
    g_passkey = pk;
    g_pairing = true;
  });
  sec.onAuthenticationComplete([](const BLEConnInfo&, bool) { g_pairing = false; });
  g_srv = BLE.createServer();
  g_srv.advertiseOnDisconnect(true);
  g_srv.onConnect([](BLEServer&, const BLEConnInfo& c) { g_newest = c.getHandle(); });
  g_srv.onDisconnect([](BLEServer&, const BLEConnInfo& c, uint8_t) {
    g_pairing = false;
    const uint16_t h = c.getHandle();
    if (h == g_sessConn.load()) g_sessDropped = true;
    if (h == g_lastWriter.load()) g_writerDropped = true;
    g_discSeq.fetch_add(1);
  });
  BLEService svc = g_srv.createService(kSvc);
  BLECharacteristic rx = svc.createCharacteristic(kRx, BLEProperty::Write | BLEProperty::WriteNR, BLEPermission::WriteAuthenticated);
  g_tx = svc.createCharacteristic(kTx, BLEProperty::Notify, BLEPermission::None);  // khai quyen doc thi thu vien an di
  rx.onWrite([](BLECharacteristic& c, const BLEConnInfo& ci) {
    if (!ci.isEncrypted() || !ci.isAuthenticated()) return;  // ngoai quyen WriteAuthenticated: khong tin, chi nhan tu ket noi da ma hoa + xac thuc
    g_lastWriter = ci.getHandle();
    size_t len = 0;
    const uint8_t* d = c.getValue(&len);
    if (!d || !len) return;
    g_ring.push(d, len);
    g_rxSeq.fetch_add(1);
  });
  g_srv.start();
  BLEAdvertising adv = BLE.getAdvertising();
  adv.addServiceUUID(kSvc);
  adv.start();
  g_on = true;
  g_activity = millis();
  g_poll = g_activity;
  g_seenDisc = 0; g_seenRx = 0; g_conns = 0; g_authed = false;
  return true;
}

void bleStop() {
  if (!g_on) return;
  g_on = false;
  BLE.end(false);
  g_ring.clear();
  g_pairing = false;
  g_passkey = 0;  // khong giu ma ghep sau khi tat
  g_rd = LineReader();
}

static void notifyLine(const std::string& reply) {
  for (const std::string& pkt : splitPackets(reply, 244)) {
    for (int tries = 0; tries < 20; ++tries) {  // hang doi ban thi cho 5 ms thu lai
      if (g_tx.notify((const uint8_t*)pkt.data(), pkt.size())) break;
      delay(5);
    }
  }
}

static void abortBleSession(ProtoHost& host) {
  if (host.gate().held() && host.gate().owner() == Chan::Ble) {
    host.img().abort();
    host.gate().ended();
  }
  g_sessConn = kNone;
}

void bleLoop(Model& m, ProtoHost& host, uint32_t now) {
  BleInfo& b = m.env.ble;
  if (!g_on) { b.pct = -1; return; }

  // Ket noi mat: chi huy phien tai khi chinh ket noi da gui img_begin roi di (ket noi la khong lam gi ca).
  const uint32_t ds = g_discSeq.load();
  if (ds != g_seenDisc) {
    g_seenDisc = ds;
    g_poll = now - kPollMs;  // do lai danh sach ket noi ngay
    g_activity = now;
  }
  if (g_writerDropped.exchange(false)) {  // ket noi dang ghi bi mat: bo dong do dang va byte cu
    g_rd = LineReader();
    g_ring.clear();
  }
  if (g_sessDropped.exchange(false)) abortBleSession(host);

  // Dinh ky: moi nhat thang, quang ba lai, xac thuc
  if ((int32_t)(now - g_poll) >= (int32_t)kPollMs) {
    g_poll = now;
    const std::vector<BLEConnInfo> cs = g_srv.getConnections();
    g_conns = cs.size();
    const uint16_t newest = g_newest.load();
    // Moi nhat thang chi khi ket noi moi nhat da xac thuc xong: ket noi la khong duoc dong ket noi dien thoai da ghep.
    bool newestAuthed = false;
    for (const BLEConnInfo& c : cs) if (c.getHandle() == newest && c.isAuthenticated() && c.isEncrypted()) newestAuthed = true;
    if (g_conns > 1 && newestAuthed) for (const BLEConnInfo& c : cs) if (c.getHandle() != newest) g_srv.disconnect(c.getHandle());
    g_authed = false;
    for (const BLEConnInfo& c : cs) {
      if (!c.isAuthenticated() || !c.isEncrypted()) continue;
      g_authed = true;
      bool done = false;
      for (uint16_t h : g_tuned) if (h == c.getHandle()) done = true;
      if (!done) {  // xin khoang ket noi ngan 7,5-15 ms, latency 0, timeout 4 s (dien thoai co the tu choi)
        g_tuned.push_back(c.getHandle());
        BLEConnParams p{6, 12, 0, 400};
        g_srv.updateConnParams(c.getHandle(), p);
      }
    }
    for (size_t i = g_tuned.size(); i-- > 0;) {  // quen cac ket noi da mat
      bool alive = false;
      for (const BLEConnInfo& c : cs) if (c.getHandle() == g_tuned[i]) alive = true;
      if (!alive) g_tuned.erase(g_tuned.begin() + i);
    }
    // Phien BLE ma ket noi giu no khong con nua (bo lo su kien ngat): huy
    const uint16_t sc = g_sessConn.load();
    if (sc != kNone) {
      bool alive = false;
      for (const BLEConnInfo& c : cs) if (c.getHandle() == sc) alive = true;
      if (!alive) abortBleSession(host);
    }
    // Dang ket noi thi stack ngung quang ba: bat lai de dien thoai moi van vao duoc
    BLEAdvertising adv = BLE.getAdvertising();
    if (g_conns > 0 && g_conns < 3 && !adv.isAdvertising()) adv.start();
  }

  // Doc hang doi -> dong -> lenh. Mat byte (hang doi day): bo dong hong tai dung diem roi, dong tot sau do con nguyen.
  size_t budget = kPerLoop;
  for (;;) {
    const int drop = g_ring.takeDrop();
    if (drop == 1) g_rd.discardLine();
    else if (drop == 2) { g_rd = LineReader(); notifyLine(tooLongReply()); }  // dong hong ket thuc ngay diem roi
    uint8_t byte;
    if (!budget || !g_ring.pop(byte)) break;
    --budget;
    switch (g_rd.feed((char)byte)) {
      case LineReader::Res::Line: {
        const bool had = host.gate().held() && host.gate().owner() == Chan::Ble;
        const std::string rep = handleLine(g_rd.line(), m, host, now, Chan::Ble);
        // phien BLE vua bat dau: ghi nho ket noi da gui img_begin
        const bool has = host.gate().held() && host.gate().owner() == Chan::Ble;
        if (has && !had) g_sessConn = g_lastWriter.load();
        else if (!has) g_sessConn = kNone;
        notifyLine(rep);
        break;
      }
      case LineReader::Res::TooLong: notifyLine(tooLongReply()); break;
      case LineReader::Res::None: break;
    }
  }
  const uint32_t rs = g_rxSeq.load();
  if (rs != g_seenRx) { g_seenRx = rs; g_activity = now; }

  // Trang thai cho man hinh
  const bool recv = host.img().uploading() && host.gate().held() && host.gate().owner() == Chan::Ble;
  if (g_conns == 0) b.state = BleState::Waiting;
  else if (g_pairing.load()) b.state = BleState::Pairing;
  else if (!g_authed) b.state = BleState::Waiting;  // da noi nhung chua ghep xong
  else b.state = recv ? BleState::Receiving : BleState::Connected;
  b.connected = g_conns > 0 || g_pairing.load();
  b.passkey = b.state == BleState::Pairing ? g_passkey.load() : 0;
  b.pct = b.state == BleState::Receiving ? host.img().pct() : -1;

  // Dang ket noi thi giu; khong ket noi va khong lenh 120 s thi tu tat
  if (g_conns > 0) g_activity = now;
  else if ((int32_t)(now - g_activity) >= (int32_t)kIdleOffMs) {
    bleStop();
    b.state = BleState::Off;
    b.pct = -1;
    b.passkey = 0;
    b.connected = false;
  }
}
#endif
