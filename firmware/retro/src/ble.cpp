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
static constexpr size_t kPerLoop = 1024;        // byte lay toi da moi vong (mot chunk la ~1,4 KB/dong)

static bool g_on = false;
static BLEServer g_srv;
static BLECharacteristic g_tx;
static LineReader g_rd;
static uint32_t g_activity = 0, g_poll = 0, g_seenDisc = 0, g_seenRx = 0;
static size_t g_conns = 0;
static bool g_authed = false;

static ByteRing g_ring(4096);  // ghi trong callback BLE, doc trong loop
// Trang thai do callback dat
static std::atomic<uint32_t> g_discSeq{0}, g_rxSeq{0};
static std::atomic<uint16_t> g_newest{0xFFFF};
static std::atomic<bool> g_pairing{false};
static std::atomic<uint32_t> g_passkey{0};

bool bleActive() { return g_on; }

bool bleStart() {
  if (g_on) return true;
  const uint32_t fr = esp_get_free_heap_size();
  const uint32_t blk = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  if (fr < kNeedFree || blk < kNeedBlock) return false;
  g_ring.clear(); g_discSeq = 0; g_rxSeq = 0; g_newest = 0xFFFF;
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
  g_srv.onDisconnect([](BLEServer&, const BLEConnInfo&, uint8_t) {
    g_pairing = false;
    g_discSeq.fetch_add(1);
  });
  BLEService svc = g_srv.createService(kSvc);
  BLECharacteristic rx = svc.createCharacteristic(kRx, BLEProperty::Write | BLEProperty::WriteNR, BLEPermission::WriteAuthenticated);
  g_tx = svc.createCharacteristic(kTx, BLEProperty::Notify, BLEPermission::None);  // khai quyen doc thi thu vien an di
  rx.onWrite([](BLECharacteristic& c, const BLEConnInfo&) {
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

void bleLoop(Model& m, ProtoHost& host, uint32_t now) {
  BleInfo& b = m.env.ble;
  if (!g_on) { b.pct = -1; return; }

  // Ket noi mat: huy phien tai cua BLE (anh cu con nguyen), bo dong do dang, bo byte cu.
  const uint32_t ds = g_discSeq.load();
  if (ds != g_seenDisc) {
    g_seenDisc = ds;
    if (host.gate().held() && host.gate().owner() == Chan::Ble) {
      host.img().abort();
      host.gate().ended();
    }
    g_rd = LineReader();
    g_ring.clear();
    g_activity = now;
  }

  // Dinh ky: moi nhat thang, quang ba lai, xac thuc
  if ((int32_t)(now - g_poll) >= (int32_t)kPollMs) {
    g_poll = now;
    const std::vector<BLEConnInfo> cs = g_srv.getConnections();
    g_conns = cs.size();
    const uint16_t newest = g_newest.load();
    if (g_conns > 1) {
      bool hasNewest = false;
      for (const BLEConnInfo& c : cs) if (c.getHandle() == newest) hasNewest = true;
      if (hasNewest) for (const BLEConnInfo& c : cs) if (c.getHandle() != newest) g_srv.disconnect(c.getHandle());
    }
    g_authed = false;
    for (const BLEConnInfo& c : cs) if (c.getHandle() == newest && c.isAuthenticated()) g_authed = true;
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
      case LineReader::Res::Line: notifyLine(handleLine(g_rd.line(), m, host, now, Chan::Ble)); break;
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
