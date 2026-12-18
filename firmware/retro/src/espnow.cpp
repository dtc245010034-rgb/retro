#ifdef ARDUINO
#include "espnow.h"
#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <psa/crypto.h>
#include <atomic>
#include <cstring>
#include "devices.h"
#include "net.h"
#include "espnmsg.h"
#include "text.h"

namespace {

constexpr const char* kNs = "devs";  // NVS: "blob" = so thiet bi, "ch" = kenh luu lan cuoi
constexpr uint32_t kSaveDelayMs = 3000;
constexpr uint32_t kFullShowMs = 3000;

DevStore g_store;
CmdQueue g_cmds;
PairWin g_pair;
bool g_ok = false;       // esp_now_init xong va dang chay
bool g_started = false;  // espnStart da chay (so thiet bi da nap)
bool g_radioDown = false;  // radio STA tung tat: phai khoi tao lai ESP-NOW khi no tro lai
uint32_t g_retryAt = 0;    // lan thu khoi tao / them peer ke tiep
bool g_peerBad = false;    // co peer them loi: thu lai moi 5 s
uint32_t g_chAt = 0;       // lan dat lai kenh radio ke tiep khi chua noi router
bool g_scanWas = false;
bool g_psaOk = false;    // psa_crypto_init xong (mot lan)
uint8_t g_ch = 1;
bool g_connected = false;  // dang noi router: kenh theo router, khong tu dat kenh radio
bool g_devDirty = true;    // can nap lai m.env.devs
bool g_saveDirty = false;  // blob so thiet bi can ghi (chi khi them/quen thiet bi)
bool g_chDirty = false;    // kenh moi can ghi (hiem: router doi kenh)
uint32_t g_saveAt = 0;
uint32_t g_fullAt = 0;
uint16_t g_seq = 0;
psa_key_id_t g_key = 0;  // khoa X25519 cua cua so ghep dang mo
uint8_t g_pub[32];
// Sau khi nguoi dung OK, PAIR_OK co the mat: trong 10 s dock tra lai PAIR_OK (cung khoa cong khai) cho PAIR_REQ cung MAC va cung khoa.
// Khoa X25519 cua lan ghep song den het khoang nay de hai ben luon ra cung LMK.
constexpr uint32_t kResendMs = 10000;
bool g_resend = false;
uint32_t g_resendUntil = 0;
uint8_t g_resendMac[6];
uint8_t g_resendPeer[32];

// ---- hang doi nhan: mot nguoi ghi (task Wi-Fi), mot nguoi doc (appLoop); khong heap, day thi bo goi moi
struct Rx { uint8_t mac[6]; uint8_t len; bool bcast; uint8_t d[kEspnMaxLen]; };
constexpr uint8_t kRing = 8;
Rx g_ring[kRing];
std::atomic<uint8_t> g_head{0}, g_tail{0};

void onRecv(const esp_now_recv_info_t* info, const uint8_t* d, int n) {
  if (!info || !d || n <= 0 || n > (int)kEspnMaxLen) return;
  const uint8_t h = g_head.load(std::memory_order_relaxed);
  const uint8_t nx = (uint8_t)((h + 1) % kRing);
  if (nx == g_tail.load(std::memory_order_acquire)) return;  // day
  Rx& r = g_ring[h];
  memcpy(r.mac, info->src_addr, 6);
  r.len = (uint8_t)n;
  r.bcast = info->des_addr && (info->des_addr[0] & 1);  // goi ma hoa luon la unicast
  memcpy(r.d, d, n);
  g_head.store(nx, std::memory_order_release);
}

bool popRx(Rx& r) {
  const uint8_t t = g_tail.load(std::memory_order_relaxed);
  if (t == g_head.load(std::memory_order_acquire)) return false;
  r = g_ring[t];
  g_tail.store((uint8_t)((t + 1) % kRing), std::memory_order_release);
  return true;
}

void touchSave(uint32_t now) { g_saveDirty = true; g_saveAt = now + kSaveDelayMs; }

// ---- NVS
void loadStore() {
  Preferences p;
  if (!p.begin(kNs, true)) return;
  // Doc dung kieu da ghi (putBytes): getString tren khoa kieu blob tra rong -> mat het thiet bi sau moi lan khoi dong.
  std::string b;
  const size_t n = p.isKey("blob") ? p.getBytesLength("blob") : 0;
  if (n > 0 && n <= 4096) { b.resize(n); if (p.getBytes("blob", &b[0], n) != n) b.clear(); }
  g_store.load(b);  // hong -> so rong
  const uint8_t ch = p.getUChar("ch", 1);
  g_ch = ch >= 1 && ch <= 13 ? ch : 1;
  p.end();
}

bool saveAll() {
  Preferences p;
  if (!p.begin(kNs, false)) return false;
  bool ok = true;
  if (g_saveDirty) {
    const std::string b = g_store.blob();
    if (b.empty()) p.remove("blob");
    else ok = p.putBytes("blob", b.data(), b.size()) == b.size();
  }
  if (g_chDirty) p.putUChar("ch", g_ch);
  p.end();
  return ok;
}

// ---- peer
bool addPeer(const DevRec& r) {
  esp_now_peer_info_t p = {};
  memcpy(p.peer_addr, r.mac, 6);
  p.channel = g_ch;
  p.ifidx = WIFI_IF_STA;
  p.encrypt = true;
  memcpy(p.lmk, r.lmk, 16);
  if (esp_now_is_peer_exist(r.mac)) esp_now_del_peer(r.mac);
  const bool ok = esp_now_add_peer(&p) == ESP_OK;
  memset(p.lmk, 0, sizeof p.lmk);
  return ok;
}

bool addAllPeers() {
  bool all = true;
  for (size_t i = 0; i < g_store.size(); ++i) all &= addPeer(g_store.at((int)i));
  g_peerBad = !all;
  return all;
}

// ---- khoa X25519 (PSA khoi tao mot lan; moi cua so ghep sinh mot cap khoa moi, huy khi dong)
bool keyGen() {
  if (!g_psaOk) return false;
  if (g_key) { psa_destroy_key(g_key); g_key = 0; }
  psa_key_attributes_t a = PSA_KEY_ATTRIBUTES_INIT;
  psa_set_key_type(&a, PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_MONTGOMERY));
  psa_set_key_bits(&a, 255);
  psa_set_key_algorithm(&a, PSA_ALG_ECDH);
  psa_set_key_usage_flags(&a, PSA_KEY_USAGE_DERIVE);
  if (psa_generate_key(&a, &g_key) != PSA_SUCCESS) { g_key = 0; return false; }
  size_t n = 0;
  if (psa_export_public_key(g_key, g_pub, sizeof g_pub, &n) != PSA_SUCCESS || n != 32) {
    psa_destroy_key(g_key); g_key = 0;
    return false;
  }
  return true;
}
void keyDrop() {
  if (g_key) { psa_destroy_key(g_key); g_key = 0; }
  memset(g_pub, 0, sizeof g_pub);
}
// LMK = SHA-256(bi mat || "retro-espnow-v1")[0..15]
bool keyLmk(const uint8_t peerPub[32], uint8_t out[16]) {
  if (!g_key) return false;
  uint8_t sec[32]; size_t n = 0;
  if (psa_raw_key_agreement(PSA_ALG_ECDH, g_key, peerPub, 32, sec, sizeof sec, &n) != PSA_SUCCESS || n != 32) return false;
  uint8_t buf[32 + 15]; memcpy(buf, sec, 32); memcpy(buf + 32, "retro-espnow-v1", 15);
  uint8_t h[32]; size_t hn = 0;
  const bool ok = psa_hash_compute(PSA_ALG_SHA_256, buf, sizeof buf, h, sizeof h, &hn) == PSA_SUCCESS;
  memcpy(out, h, 16);
  memset(sec, 0, sizeof sec); memset(buf, 0, sizeof buf); memset(h, 0, sizeof h);
  return ok;
}

// Gui goi khong ma hoa (PAIR_HOLD / PAIR_OK) cho MAC chua co khoa chung: peer tam khong ma hoa, roi tra peer ma hoa neu MAC da ghep.
void sendPlain(const uint8_t mac[6], const Msg& m) {
  uint8_t buf[kEspnMaxLen];
  const size_t n = espnBuild(m, buf);
  if (!n) return;
  if (esp_now_is_peer_exist(mac)) esp_now_del_peer(mac);
  esp_now_peer_info_t p = {};
  memcpy(p.peer_addr, mac, 6); p.channel = g_ch; p.ifidx = WIFI_IF_STA; p.encrypt = false;
  if (esp_now_add_peer(&p) == ESP_OK) {
    esp_now_send(mac, buf, n);
    delay(30);  // doi goi di xong roi doi peer
    esp_now_del_peer(mac);
  }
  const int i = g_store.find(mac);
  if (i >= 0) { if (!addPeer(g_store.at(i))) g_peerBad = true; }
}
void sendPairHold(const uint8_t mac[6]) {
  Msg h; h.type = PAIR_HOLD; h.seq = ++g_seq; h.ch = g_ch;
  sendPlain(mac, h);
}
void sendPairOk(const uint8_t mac[6]) {
  Msg ok; ok.type = PAIR_OK; ok.seq = ++g_seq; memcpy(ok.pub, g_pub, 32); ok.ch = g_ch;
  sendPlain(mac, ok);
}
void sendPong(const uint8_t mac[6]) {
  Msg p; p.type = PONG; p.seq = ++g_seq;
  uint8_t buf[kEspnMaxLen];
  const size_t n = espnBuild(p, buf);
  if (n && esp_now_is_peer_exist(mac)) esp_now_send(mac, buf, n);  // peer ma hoa
}

void sendSet(const CmdQueue::Out& o) {
  if (o.dev < 0 || o.dev >= (int)g_store.size()) return;
  Msg m;
  m.type = SET; m.seq = o.seq; m.on = o.on; m.color = o.color;
  uint8_t buf[kEspnMaxLen];
  const size_t n = espnBuild(m, buf);
  if (n) esp_now_send(g_store.at(o.dev).mac, buf, n);
}

// Ghep xong: tinh LMK, tra PAIR_OK qua peer tam khong ma hoa, roi them peer co LMK.
// Khoa X25519 giu den het kResendMs de tra lai PAIR_OK neu mat (handleRx); keyDrop o espnLoop.
void finishPair(uint32_t now) {
  uint8_t mac[6], pub[32], lmk[16];
  memcpy(mac, g_pair.mac(), 6);
  memcpy(pub, g_pair.pub(), 32);
  g_pair.done();
  if (!keyLmk(pub, lmk)) { keyDrop(); return; }
  sendPairOk(mac);
  g_resend = true; g_resendUntil = now + kResendMs;
  memcpy(g_resendMac, mac, 6); memcpy(g_resendPeer, pub, 32);
  const int i = g_store.add(mac, lmk, now);
  if (i >= 0) {
    if (!addPeer(g_store.at(i))) g_peerBad = true;  // thu lai trong espnLoop
    g_devDirty = true;
    touchSave(now);
  }
  memset(lmk, 0, sizeof lmk);
}

void handleRx(const Rx& r, uint32_t now) {
  Msg m;
  if (!espnParse(r.d, r.len, m)) return;
  if (m.type == PAIR_REQ) {
    // Mat PAIR_OK: cung MAC, cung khoa cong khai, trong kResendMs sau khi OK -> tra lai PAIR_OK (cung khoa dock => cung LMK).
    if (g_resend && g_key && !memcmp(r.mac, g_resendMac, 6) && !memcmp(m.pub, g_resendPeer, 32)) { sendPairOk(r.mac); return; }
    // Dang hoi cho dung MAC nay (node gui lai moi 1 s): nhac lai PAIR_HOLD, phong mat goi truoc.
    if (g_pair.asking() && !memcmp(r.mac, g_pair.mac(), 6) && !memcmp(m.pub, g_pair.pub(), 32)) { sendPairHold(r.mac); return; }
    // Chi khi cua so mo; chi cho MAC da ghep khong bi tu choi vi day (ghep lai).
    const bool storeFull = g_store.full() && g_store.find(r.mac) < 0;
    if (g_pair.onReq(r.mac, m.pub, now, storeFull)) {
      g_resend = false;  // cua so moi: bo giai doan tra lai cua lan truoc (keyGen huy khoa cu)
      if (!keyGen()) { g_pair.reject(); return; }  // khong sinh duoc khoa: khong hoi
      sendPairHold(r.mac);  // bao node khoa kenh cua dock de cho nguoi dung bam OK
    }
    return;
  }
  if (m.type != STATE || r.bcast) return;  // chi nhan STATE unicast tu thiet bi da ghep
  const int i = g_store.find(r.mac);
  if (i < 0) return;  // MAC la: bo
  if (m.why != WHY_REPLY) sendPong(r.mac);  // bang chung giai ma duoc (ma hoa): node dem that bai neu khong thay PONG
  DevRec& d = g_store.at(i);
  if (m.color >= kColorCount) return;
  // STATE why=2 chi la tra loi lenh khi seq khop mot SET dang cho; khong khop thi bo han (khong xoa lenh nao, khong cap nhat).
  if (m.why == WHY_REPLY) {
    if (!g_cmds.onState(i, m.seq, now)) return;
  } else if (g_cmds.pending(i)) {
    g_store.seen(i, now);  // dang cho tra loi SET: STATE dinh ky/nut khong ghi de on/color (tranh nhay ve gia tri cu)
    g_devDirty = true;
    return;
  }
  const bool changed = d.on != m.on || d.color != m.color;
  d.on = m.on; d.color = m.color;
  const bool flipped = g_store.seen(i, now);
  if (changed || flipped || m.why == WHY_REPLY) g_devDirty = true;
}

}  // namespace

// Khoi tao ESP-NOW tren radio dang chay: init, callback, kenh, peer. Goi luc start, va khi radio tro lai sau khi tat.
static bool radioInit() {
  if (esp_now_init() != ESP_OK) return false;
  esp_now_register_recv_cb(onRecv);
  esp_wifi_set_channel(g_ch, WIFI_SECOND_CHAN_NONE);  // chua noi router: kenh luu lan cuoi
  addAllPeers();
  g_ok = true;
  g_devDirty = true;
  return true;
}

bool espnStart(uint8_t ch) {
  loadStore();
  if (ch >= 1 && ch <= 13) g_ch = ch;
  g_psaOk = psa_crypto_init() == PSA_SUCCESS;
  g_started = true;
  g_retryAt = millis() + 10000;
  return radioInit();  // loi thi espnLoop thu lai moi 10 s
}

void espnSetChannel(uint8_t ch) {
  if (!g_ok || ch < 1 || ch > 13 || ch == g_ch) return;
  g_ch = ch;
  g_chDirty = true; g_saveAt = millis() + kSaveDelayMs;
  addAllPeers();  // cap nhat kenh peer
  if (!g_connected) esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE);
}

void espnAct(const UiAct& a, uint32_t now) {
  if (!g_ok) return;
  switch (a.kind) {
    case UiAct::DevToggle:
    case UiAct::DevColor:
      if (a.src == 0 && a.dev >= 0 && a.dev < (int)g_store.size()) {
        const DevRec& d = g_store.at(a.dev);
        const bool on = a.kind == UiAct::DevToggle ? a.arg != 0 : true;  // doi mau luc tat thi bat luon
        const uint8_t c = a.kind == UiAct::DevColor && a.arg >= 0 && a.arg < kColorCount ? (uint8_t)a.arg : d.color;
        g_cmds.send(a.dev, on, c, now);
        g_devDirty = true;
      }
      break;
    case UiAct::DevForget:
      if (a.src == 0 && a.dev >= 0 && a.dev < (int)g_store.size()) {
        uint8_t mac[6];
        memcpy(mac, g_store.at(a.dev).mac, 6);
        if (esp_now_is_peer_exist(mac)) esp_now_del_peer(mac);
        forgetDevice(g_store, g_cmds, a.dev);
        g_devDirty = true;
        touchSave(now);
      }
      break;
    case UiAct::DevPairOpen:
      g_pair.open(now);
      break;
    case UiAct::DevPairAccept: g_pair.accept(); break;
    case UiAct::DevPairReject: g_pair.reject(); break;
    default: break;
  }
}

void espnLoop(Model& m, uint32_t now, bool flashOk) {
  if (!g_started) return;
  // Radio STA tat (khong nen xay ra vi net.cpp giu STA khi tat Wi-Fi) roi tro lai: khoi tao lai ESP-NOW va them lai peer.
  const bool radioUp = (WiFi.getMode() & WIFI_MODE_STA) != 0;
  if (!radioUp) { g_radioDown = true; return; }
  if (g_radioDown) {
    g_radioDown = false;
    if (g_ok) esp_now_deinit();
    g_ok = false;
    radioInit();
  }
  if (!g_ok) {
    if ((int32_t)(now - g_retryAt) >= 0) { g_retryAt = now + 10000; radioInit(); }
    if (!g_ok) return;
  }
  if (g_peerBad && (int32_t)(now - g_retryAt) >= 0) { g_retryAt = now + 5000; addAllPeers(); }
  // Kenh: theo router khi dang noi. Chua noi (router tat, dang thu noi lai, vua quet xong): dat lai kenh luu khi radio ranh,
  // sau moi lan quet xong va moi 3 s, vi quet/thu noi lam radio troi sang kenh khac.
  g_connected = m.env.wifi && m.env.chan >= 1 && m.env.chan <= 13;
  if (g_connected) {
    espnSetChannel((uint8_t)m.env.chan);
  } else {
    const bool scanning = netScanning();
    const bool busy = scanning || m.env.wst == WifiState::Connecting;
    if (g_scanWas && !scanning) g_chAt = now;
    g_scanWas = scanning;
    if (!busy && (int32_t)(now - g_chAt) >= 0) {
      g_chAt = now + 3000;
      uint8_t pc = 0; wifi_second_chan_t sc;
      if (esp_wifi_get_channel(&pc, &sc) != ESP_OK || pc != g_ch) esp_wifi_set_channel(g_ch, WIFI_SECOND_CHAN_NONE);
    }
  }

  Rx r;
  for (int n = 0; n < 4 && popRx(r); ++n) handleRx(r, now);

  g_pair.tick(now);
  if (g_pair.accepted()) finishPair(now);
  if (g_resend && (int32_t)(now - g_resendUntil) >= 0) g_resend = false;
  if (!g_pair.isOpen() && !g_resend && g_key) keyDrop();  // dong cua so va het thoi gian tra lai: huy khoa

  // Lenh SET: gui lan dau/gui lai; het luot thi thiet bi "Khong phan hoi".
  CmdQueue::Out o;
  for (int n = 0; n < 8 && g_cmds.due(now, o); ++n) sendSet(o);
  int fd;
  while (g_cmds.failed(fd)) {
    if (fd >= 0 && fd < (int)g_store.size()) g_store.at(fd).ok = false;
    g_devDirty = true;
  }
  if (g_store.tickOffline(now)) g_devDirty = true;

  if (g_devDirty) {
    g_devDirty = false;
    std::vector<Device> v;
    for (size_t i = 0; i < g_store.size(); ++i) {
      const DevRec& d = g_store.at((int)i);
      Device dv;
      dv.name = cleanText("Đèn " + std::to_string((int)d.num), 24);
      dv.on = d.on; dv.ok = d.ok; dv.pending = g_cmds.pending((int)i);
      dv.icon = DevIcon::Bulb; dv.color = d.color; dv.src = 0; dv.idx = (int)i;
      v.push_back(dv);
    }
    m.env.devs = v;
  }

  // Cua so ghep -> Model
  m.pairOpen = g_pair.isOpen();
  m.pairLeft = g_pair.secondsLeft(now);
  m.pairNum = g_pair.asking() ? g_store.numFor(g_pair.mac()) : 0;
  if (g_pair.full()) {
    if (!m.pairFull) g_fullAt = now;
    m.pairFull = true;
    if ((int32_t)(now - g_fullAt) >= (int32_t)kFullShowMs) { g_pair.clearFull(); m.pairFull = false; }
  } else {
    m.pairFull = false;
  }

  if ((g_saveDirty || g_chDirty) && flashOk && (int32_t)(now - g_saveAt) >= 0) {
    if (saveAll()) { g_saveDirty = false; g_chDirty = false; }
    else g_saveAt = now + 30000;
  }
}
#endif

uint8_t espnChannel() { return g_ch; }
size_t espnDeviceCount() { return g_store.size(); }
