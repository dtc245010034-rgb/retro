// Spike chang 6: BLE tren dock, do RAM khi bat/tat nhieu lan, toc do ghi tu dien thoai, ghep ma 6 so.
// Lenh qua Serial (921600): "on" bat BLE, "off" tat (khong giai phong controller), "heap" in RAM, "forget" xoa ghep.
// Dich vu: RX (Write | WriteNR, can ghep co ma) nhan du lieu; TX (Notify) tra ket qua.
// Goi tin RX: byte dau 'R' = dat lai bo dem, 'D' + du lieu = cong don, 'Q' = hoi -> TX notify JSON.
#include <Arduino.h>
#include <BLE.h>
#include <esp_heap_caps.h>
#include <esp_rom_crc.h>

static const BLEUUID SVC("7e1a0001-5c3b-4e6a-9a59-2f1c0d0e0a01");
static const BLEUUID RX_UUID("7e1a0002-5c3b-4e6a-9a59-2f1c0d0e0a01");
static const BLEUUID TX_UUID("7e1a0003-5c3b-4e6a-9a59-2f1c0d0e0a01");

static BLECharacteristic g_tx;
static volatile uint32_t g_n = 0, g_crc = 0, g_t0 = 0, g_t1 = 0, g_writes = 0;
static volatile bool g_query = false;
static volatile uint16_t g_mtu = 23;
static bool g_on = false;

static void heap(const char* tag) {
  Serial.printf("{\"evt\":\"heap\",\"tag\":\"%s\",\"free\":%u,\"min\":%u,\"block\":%u}\n", tag, (unsigned)esp_get_free_heap_size(),
                (unsigned)esp_get_minimum_free_heap_size(), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
}

static void bleOn() {
  if (g_on) return;
  heap("before_on");
  BTStatus st = BLE.begin("Retro");
  if (!st) { Serial.printf("{\"evt\":\"err\",\"msg\":\"begin %s\"}\n", st.toString()); return; }
  BLESecurity sec = BLE.getSecurity();
  sec.setRandomPassKey();
  sec.regenPassKeyOnConnect(true);
  sec.setIOCapability(BLEIOCapability::DisplayOnly);
  sec.setAuthenticationMode(true, true, true);  // bond, MITM, secure connections
  sec.onPassKeyDisplay([](const BLEConnInfo&, uint32_t pk) { Serial.printf("{\"evt\":\"passkey\",\"code\":\"%06lu\"}\n", (unsigned long)pk); });
  sec.onAuthenticationComplete([](const BLEConnInfo&, bool ok) { Serial.printf("{\"evt\":\"auth\",\"ok\":%s}\n", ok ? "true" : "false"); });
  BLEServer srv = BLE.createServer();
  srv.onConnect([](BLEServer&, const BLEConnInfo&) { Serial.println("{\"evt\":\"connect\"}"); });
  srv.onDisconnect([](BLEServer&, const BLEConnInfo&, uint8_t r) { Serial.printf("{\"evt\":\"disconnect\",\"reason\":%u}\n", r); });
  srv.onMtuChanged([](BLEServer&, const BLEConnInfo&, uint16_t m) { g_mtu = m; Serial.printf("{\"evt\":\"mtu\",\"mtu\":%u}\n", m); });
  BLEService svc = srv.createService(SVC);
  BLECharacteristic rx = svc.createCharacteristic(RX_UUID, BLEProperty::Write | BLEProperty::WriteNR, BLEPermission::WriteAuthenticated);
  g_tx = svc.createCharacteristic(TX_UUID, BLEProperty::Notify, BLEPermission::ReadAuthenticated);
  rx.onWrite([](BLECharacteristic& c, const BLEConnInfo&) {
    size_t len = 0;
    const uint8_t* d = c.getValue(&len);
    if (!d || !len) return;
    if (d[0] == 'R') { g_n = 0; g_crc = 0; g_writes = 0; g_t0 = millis(); g_t1 = g_t0; }
    else if (d[0] == 'D') { g_crc = esp_rom_crc32_le(g_crc, d + 1, len - 1); g_n += len - 1; ++g_writes; g_t1 = millis(); }
    else if (d[0] == 'Q') g_query = true;
  });
  srv.start();
  BLEAdvertising adv = BLE.getAdvertising();
  adv.addServiceUUID(SVC);
  adv.start();
  g_on = true;
  heap("after_on");
}

static void bleOff() {
  if (!g_on) return;
  BLE.end(false);
  g_on = false;
  delay(200);
  heap("after_off");
}

void setup() {
  Serial.begin(921600);
  delay(300);
  Serial.println("{\"evt\":\"hello\",\"device\":\"spike_ble\"}");
  heap("boot");
}

void loop() {
  static String line;
  while (Serial.available()) {
    char ch = (char)Serial.read();
    if (ch == '\n') {
      line.trim();
      if (line == "on") bleOn();
      else if (line == "off") bleOff();
      else if (line == "heap") heap("ask");
      else if (line == "forget") { Serial.printf("{\"evt\":\"forget\",\"ok\":%s}\n", BLE.isInitialized() && (bool)BLE.getSecurity().deleteAllBonds() ? "true" : "false"); }
      line = "";
    } else line += ch;
  }
  if (g_query && g_on) {
    g_query = false;
    char buf[160];
    int n = snprintf(buf, sizeof buf, "{\"n\":%u,\"crc\":%u,\"ms\":%u,\"w\":%u,\"mtu\":%u,\"min\":%u}", (unsigned)g_n, (unsigned)g_crc,
                     (unsigned)(g_t1 - g_t0), (unsigned)g_writes, (unsigned)g_mtu, (unsigned)esp_get_minimum_free_heap_size());
    g_tx.notify((const uint8_t*)buf, n);
    Serial.println(buf);
  }
  static uint32_t last = 0;
  if (millis() - last > 5000) { last = millis(); if (g_on) heap("tick"); }
  delay(2);
}
