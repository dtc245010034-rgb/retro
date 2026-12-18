#ifdef ARDUINO
#include "net.h"
#include "espnow.h"
#include <Preferences.h>
#include <WiFi.h>
#include <time.h>
#include <atomic>
#include <vector>
#include "proto.h"
#include "text.h"

namespace {

// ---- hang doi su kien: mot nguoi ghi (task Wi-Fi), mot nguoi doc (appLoop); khong heap, day thi bo su kien moi
struct Ev { uint8_t kind; int16_t reason; };  // kind: 1 = co IP, 2 = mat ket noi
constexpr uint8_t kRing = 16;
Ev g_ring[kRing];
std::atomic<uint8_t> g_head{0}, g_tail{0};

void onWifiEvent(arduino_event_t* e) {
  Ev ev;
  if (e->event_id == ARDUINO_EVENT_WIFI_STA_GOT_IP) ev = {1, 0};
  else if (e->event_id == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) ev = {2, (int16_t)e->event_info.wifi_sta_disconnected.reason};
  else return;
  const uint8_t h = g_head.load(std::memory_order_relaxed);
  const uint8_t nx = (uint8_t)((h + 1) % kRing);
  if (nx == g_tail.load(std::memory_order_acquire)) return;  // day
  g_ring[h] = ev;
  g_head.store(nx, std::memory_order_release);
}

bool popEv(Ev& ev) {
  const uint8_t t = g_tail.load(std::memory_order_relaxed);
  if (t == g_head.load(std::memory_order_acquire)) return false;
  ev = g_ring[t];
  g_tail.store((uint8_t)((t + 1) % kRing), std::memory_order_release);
  return true;
}

// ---- NVS namespace "wifi": n = so mang, s0..s4 = SSID, p0..p4 = mat khau
constexpr const char* kNs = "wifi";
uint32_t g_savedRev = 0, g_saveRetryAt = 0;
bool g_saveFailed = false;

bool loadNets(WifiMgr& w) {
  Preferences p;
  if (!p.begin(kNs, true)) return true;  // chua co namespace: chua luu mang nao
  const uint8_t n = p.getUChar("n", 0);
  for (uint8_t i = 0; i < n && i < kWifiMaxNets; ++i) {
    char ks[4] = {'s', (char)('0' + i), 0, 0}, kp[4] = {'p', (char)('0' + i), 0, 0};
    const String s = p.getString(ks, ""), pw = p.getString(kp, "");
    w.add(std::string(s.c_str(), s.length()), std::string(pw.c_str(), pw.length()));
  }
  p.end();
  return true;
}

bool saveNets(const WifiMgr& w) {
  Preferences p;
  if (!p.begin(kNs, false)) return false;
  bool ok = p.putUChar("n", (uint8_t)w.nets().size()) > 0;
  for (uint8_t i = 0; i < kWifiMaxNets; ++i) {
    char ks[4] = {'s', (char)('0' + i), 0, 0}, kp[4] = {'p', (char)('0' + i), 0, 0};
    if (i < w.nets().size()) {
      const WifiNet& n = w.nets()[i];
      ok &= p.putString(ks, n.ssid.c_str()) > 0;
      p.putString(kp, n.pass.c_str());  // mat khau rong: putString tra 0 nhung van hop le
    } else {
      p.remove(ks);
      p.remove(kp);
    }
  }
  p.end();
  return ok;
}

// ---- trang thai
bool g_scanning = false;
uint32_t g_scanAt = 0;
// Radio dang noi thi scanNetworks bao FAILED: giu yeu cau, thu lai moi vong toi 15 s roi tra danh sach rong.
bool g_scanPending = false;
uint32_t g_scanPendAt = 0;
WifiState g_prevState = WifiState::NoSaved;
int g_prevReason = 0;
uint32_t g_rssiAt = 0;
bool g_rssiNow = true;  // doc RSSI ngay (khong dung g_rssiAt = 0: so sanh co dau hong sau ~24,8 ngay)
std::string g_ssid, g_ip;
bool g_timeCfg = false;  // configTime da goi (lan dau co mang)
uint32_t g_ntpAt = 0;    // millis() den lan doc gio NTP ke tiep

void connectTo(const WifiNet& n) {
  WiFi.disconnect(false, false);  // huy lan thu truoc (su kien ly do 8 bi WifiMgr bo qua)
  WiFi.mode(WIFI_STA);
  // Co cong tac ESP-NOW: noi lai chi do dung kenh dang dung (khong nhay kenh, cong tac khong mat lien lac khi router
  // tat). Cu 5 lan thu thi 1 lan do du kenh, phong router doi kenh.
  static uint32_t attempts = 0;
  const uint8_t ch = (espnDeviceCount() > 0 && (++attempts % 5) != 0) ? espnChannel() : 0;
  if (n.pass.empty()) WiFi.begin(n.ssid.c_str(), nullptr, ch);
  else WiFi.begin(n.ssid.c_str(), n.pass.c_str(), ch);
}

}  // namespace

void netInit(WifiMgr& w) {
  WiFi.persistent(false);  // khong de loi Arduino ghi SSID/mat khau vao NVS rieng cua no
  WiFi.setAutoReconnect(false);  // WifiMgr tu quyet dinh thu lai
  WiFi.mode(WIFI_STA);
  WiFi.onEvent(onWifiEvent);
  loadNets(w);
  g_savedRev = w.rev();
}

bool netScanning() { return g_scanning || g_scanPending; }

bool netScan(bool wifiOn) {
  if (!wifiOn) return false;
  if (g_scanning) return true;
  WiFi.mode(WIFI_STA);
  if (WiFi.scanNetworks(true, false) == WIFI_SCAN_FAILED) {
    if (!g_scanPending) { g_scanPending = true; g_scanPendAt = millis(); }
    return true;
  }
  g_scanPending = false;
  g_scanning = true;
  g_scanAt = millis();
  return true;
}

void netLoop(WifiMgr& w, Env& env, TimeSource& ts, uint32_t now, void (*emit)(const std::string&)) {
  Ev ev;
  while (popEv(ev)) {
    if (ev.kind == 1) {
      w.onConnected(now);
      g_ssid = cleanText(std::string(WiFi.SSID().c_str()), 32);
      g_ip = WiFi.localIP().toString().c_str();
      g_rssiNow = true;
      if (!g_timeCfg) {
        configTime(0, 0, "pool.ntp.org", "time.google.com");  // UTC; UI tu cong UTC+7
        g_timeCfg = true;
        g_ntpAt = now;
      }
    } else {
      w.onDisconnected(ev.reason, now);
    }
  }
  switch (w.tick(now)) {
    // Dang quet (hoac cho quet): bo lan thu nay, WifiMgr tu chuyen luot sau 20 s; quet xong la thu tiep.
    case WifiMgr::Act::Begin: if (w.target() && !g_scanning && !g_scanPending) connectTo(*w.target()); break;
    // Tat Wi-Fi: chi ngat ket noi, KHONG tat radio (disconnect(false)): giu STA chay de ESP-NOW van song o kenh da luu.
    case WifiMgr::Act::Disconnect: WiFi.disconnect(false, false); break;
    case WifiMgr::Act::None: break;
  }

  if (w.rev() != g_savedRev && (!g_saveFailed || (int32_t)(now - g_saveRetryAt) >= 0)) {
    if (saveNets(w)) { g_savedRev = w.rev(); g_saveFailed = false; }
    else { g_saveFailed = true; g_saveRetryAt = now + 30000; }
  }

  const WifiState st = w.state();
  env.wst = st;
  env.werr = w.lastErr();
  env.wreason = w.lastReason();
  env.wifi = st == WifiState::Connected;
  if (env.wifi) {
    if (g_rssiNow || (int32_t)(now - g_rssiAt) >= 0) { env.rssi = WiFi.RSSI(); g_rssiAt = now + 5000; g_rssiNow = false; }
    env.ssid = g_ssid;
    env.ip = g_ip;
    env.bars = barsFromRssi(env.rssi);
    env.chan = WiFi.channel();
  } else {
    env.chan = 0;
    env.ssid.clear();
    env.ip.clear();
    env.rssi = 0;
    env.bars = 0;
  }
  if (env.wifi && (int32_t)(now - g_ntpAt) >= 0) {
    const time_t t = time(nullptr);
    const bool synced = t > 1700000000;  // truoc khi SNTP xong, he thong con o nam 1970
    if (synced) ts.fromNtp((int64_t)t, now);
    g_ntpAt = now + (synced ? 60000u : 2000u);
  }
  if (st != g_prevState) {
    g_prevState = st;
    g_prevReason = w.lastReason();
    emit(wifiEvent(st, g_prevReason));
  }

  if (g_scanPending && !g_scanning) {
    if (WiFi.status() != WL_CONNECTED) WiFi.disconnect(false, false);  // dung lan noi dang do de radio quet duoc
    if (WiFi.scanNetworks(true, false) != WIFI_SCAN_FAILED) {
      g_scanPending = false;
      g_scanning = true;
      g_scanAt = now;
    } else if ((int32_t)(now - g_scanPendAt) >= 15000) {
      g_scanPending = false;
      emit(scanEvent({}));
    }
  }

  if (g_scanning) {
    const int n = WiFi.scanComplete();
    const bool timeout = (int32_t)(now - g_scanAt) >= 15000;
    if (n >= 0 || n == WIFI_SCAN_FAILED || timeout) {
      std::vector<ScanNet> out;
      for (int i = 0; i < n && out.size() < 20; ++i) {
        ScanNet s;
        s.ssid = WiFi.SSID(i).c_str();
        s.rssi = WiFi.RSSI(i);
        s.open = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
        out.push_back(s);
      }
      WiFi.scanDelete();
      g_scanning = false;
      emit(scanEvent(out));
    }
  }
}
#endif
