#ifdef ARDUINO
#include "fetch.h"
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <atomic>
#include <cstring>
#include <ctime>

namespace {

// 12 KB: phase 0 chay HTTPS voi 12 KB; 8 KB chua do tren board (xem "fetchStack" trong status).
constexpr uint32_t kStackBytes = 12288;
// Truoc khi mo TLS can du heap (hai bo dem 16 KB + trang thai bat tay): thieu thi bo lan nay, de lui lich.
constexpr uint32_t kMinFreeHeap = 60 * 1024, kMinBlock = 45 * 1024;
constexpr uint32_t kTimeoutMs = 10000;  // ket noi, bat tay TLS, va doc than: moi buoc toi da 10 s
constexpr size_t kUrlMax = 256;

struct Req { char url[kUrlMax]; uint32_t id; };

char g_body[kFetchBodyMax + 1];
QueueHandle_t g_reqQ = nullptr, g_resQ = nullptr;
TaskHandle_t g_task = nullptr;
std::atomic<bool> g_busy{false};  // tu luc fetchRequest toi luc fetchPoll tra ket qua

FetchResult doFetch(const char* url) {
  FetchResult r{0, kFetchErrBegin, 0};
  g_body[0] = 0;
  // Chung chi chi kiem duoc khi dong ho he thong dung (NTP): chua co thi khong ket noi (tranh loi "chua hop le" gia).
  if (time(nullptr) < 1700000000) return {0, kFetchErrNoTime, 0};
  if (esp_get_free_heap_size() < kMinFreeHeap || heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) < kMinBlock)
    return {0, kFetchErrLowHeap, 0};
  NetworkClientSecure client;
  client.useBuiltinCACertBundle();
  client.setHandshakeTimeout(10);  // giay; mac dinh 120 s
  HTTPClient http;
  http.setConnectTimeout(kTimeoutMs);
  http.setTimeout(kTimeoutMs);
  http.setReuse(false);
  http.useHTTP10(true);  // tranh "chunked": doc than thang tu luong
  if (!http.begin(client, url)) return r;
  const int code = http.GET();
  if (code != 200) {
    r.status = code == 0 ? kFetchErrBegin : code;  // HTTPClient: am = loi ket noi, giu nguyen ma
    http.end();
    return r;
  }
  const int size = http.getSize();  // -1 neu khong biet
  if (size > (int)kFetchBodyMax) { http.end(); return {0, kFetchErrTooBig, 0}; }
  NetworkClient* s = http.getStreamPtr();
  size_t len = 0;
  const uint32_t t0 = millis();
  bool tooBig = false;
  while ((http.connected() || s->available() > 0) && (size < 0 || len < (size_t)size) && millis() - t0 < kTimeoutMs) {
    const int avail = s->available();
    if (avail <= 0) { vTaskDelay(pdMS_TO_TICKS(5)); continue; }
    if (len >= kFetchBodyMax) { tooBig = true; break; }
    size_t want = (size_t)avail;
    if (want > kFetchBodyMax - len) want = kFetchBodyMax - len;
    const int n = s->readBytes(g_body + len, want);
    if (n > 0) len += (size_t)n;
  }
  http.end();
  g_body[len] = 0;
  if (tooBig) return {0, kFetchErrTooBig, 0};
  if (size >= 0 && len < (size_t)size) return {0, kFetchErrTruncated, 0};  // chua du Content-Length
  if (len == 0) return {0, kFetchErrTruncated, 0};
  return {0, 200, len};
}

void fetchTask(void*) {
  for (;;) {
    Req req;
    if (xQueueReceive(g_reqQ, &req, portMAX_DELAY) != pdTRUE) continue;
    FetchResult r = doFetch(req.url);
    r.id = req.id;
    xQueueSend(g_resQ, &r, portMAX_DELAY);
  }
}

}  // namespace

bool fetchInit() {
  if (g_task) return true;
  // Task doc g_reqQ/g_resQ ngay khi chay, nen gan truoc xTaskCreate; that bai thi tra ve nullptr (fetchRequest tu choi).
  g_reqQ = xQueueCreate(1, sizeof(Req));
  g_resQ = xQueueCreate(1, sizeof(FetchResult));
  TaskHandle_t t = nullptr;
  if (g_reqQ && g_resQ) xTaskCreate(fetchTask, "fetch", kStackBytes, nullptr, 1, &t);
  if (!t) {  // thieu bo nho: don dep; thoi tiet khong co du lieu nhung may khong treo
    if (g_reqQ) vQueueDelete(g_reqQ);
    if (g_resQ) vQueueDelete(g_resQ);
    g_reqQ = g_resQ = nullptr;
    return false;
  }
  g_task = t;
  return true;
}

bool fetchRequest(const char* url, uint32_t id) {
  if (!g_task || !url || std::strlen(url) >= kUrlMax) return false;
  bool exp = false;
  if (!g_busy.compare_exchange_strong(exp, true)) return false;
  Req req;
  std::strncpy(req.url, url, kUrlMax - 1);
  req.url[kUrlMax - 1] = 0;
  req.id = id;
  if (xQueueSend(g_reqQ, &req, 0) != pdTRUE) { g_busy = false; return false; }
  return true;
}

bool fetchBusy() { return g_busy.load(); }

int fetchStackFree() { return g_task ? (int)uxTaskGetStackHighWaterMark(g_task) : -1; }  // ESP-IDF: don vi byte

bool fetchPoll(FetchResult& r) {
  if (!g_resQ || xQueueReceive(g_resQ, &r, 0) != pdTRUE) return false;
  g_busy = false;
  return true;
}

const char* fetchBody() { return g_body; }
#endif
