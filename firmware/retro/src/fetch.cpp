#ifdef ARDUINO
#include "fetch.h"
#include <Arduino.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <atomic>
#include <cstring>
#include <ctime>

namespace {

constexpr uint32_t kStackBytes = 8192;
constexpr uint32_t kTimeoutMs = 10000;  // ket noi, bat tay TLS, va doc than: moi buoc toi da 10 s
constexpr size_t kUrlMax = 256;

struct Req { char url[kUrlMax]; };

char g_body[kFetchBodyMax + 1];
QueueHandle_t g_reqQ = nullptr, g_resQ = nullptr;
std::atomic<bool> g_busy{false};  // tu luc fetchRequest toi luc fetchPoll tra ket qua

FetchResult doFetch(const char* url) {
  FetchResult r{-3, 0};
  g_body[0] = 0;
  // Chung chi chi kiem duoc khi dong ho he thong dung (NTP): chua co thi khong ket noi (tranh loi "chua hop le" gia).
  if (time(nullptr) < 1700000000) return {-1, 0};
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
    r.status = code == 0 ? -3 : code;  // HTTPClient: am = loi ket noi; 0 khong gap, coi nhu khong bat dau duoc
    http.end();
    return r;
  }
  const int size = http.getSize();  // -1 neu khong biet
  if (size > (int)kFetchBodyMax) { http.end(); return {-2, 0}; }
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
  if (tooBig) return {-2, 0};
  if (size >= 0 && len < (size_t)size) return {-4, 0};  // chua du Content-Length
  if (len == 0) return {-4, 0};
  return {200, len};
}

void fetchTask(void*) {
  for (;;) {
    Req req;
    if (xQueueReceive(g_reqQ, &req, portMAX_DELAY) != pdTRUE) continue;
    const FetchResult r = doFetch(req.url);
    xQueueSend(g_resQ, &r, portMAX_DELAY);
  }
}

}  // namespace

void fetchInit() {
  if (g_reqQ) return;
  g_reqQ = xQueueCreate(1, sizeof(Req));
  g_resQ = xQueueCreate(1, sizeof(FetchResult));
  if (!g_reqQ || !g_resQ) return;
  xTaskCreate(fetchTask, "fetch", kStackBytes, nullptr, 1, nullptr);
}

bool fetchRequest(const char* url) {
  if (!g_reqQ || !url || std::strlen(url) >= kUrlMax) return false;
  bool exp = false;
  if (!g_busy.compare_exchange_strong(exp, true)) return false;
  Req req;
  std::strncpy(req.url, url, kUrlMax - 1);
  req.url[kUrlMax - 1] = 0;
  if (xQueueSend(g_reqQ, &req, 0) != pdTRUE) { g_busy = false; return false; }
  return true;
}

bool fetchPoll(FetchResult& r) {
  if (!g_resQ || xQueueReceive(g_resQ, &r, 0) != pdTRUE) return false;
  g_busy = false;
  return true;
}

const char* fetchBody() { return g_body; }
#endif
