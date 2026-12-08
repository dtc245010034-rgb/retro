// Lay du lieu qua HTTPS (chi tren board): mot task FreeRTOS rieng (stack 8 KB), giao tiep bang hang doi.
// appLoop khong bao gio bi chan: fetchRequest() chi bo yeu cau vao hang doi, fetchPoll() chi xem ket qua.
// Kiem chung chi may chu bang bo CA Mozilla cua core (useBuiltinCACertBundle), khong bao gio setInsecure.
// Than tra loi toi da 4 KB vao mot bo dem tinh (khong cap phat heap them); luon co NUL o cuoi.
#pragma once
#ifdef ARDUINO
#include <cstddef>
#include <cstdint>

constexpr size_t kFetchBodyMax = 4096;

// Ma loi cua ta nam trong -100..-199 de khong dung voi ma am cua HTTPClient (-1..-11) hay ma HTTP (> 0).
constexpr int kFetchErrNoTime = -101;    // dong ho he thong chua dung (chua co NTP)
constexpr int kFetchErrTooBig = -102;    // than tra loi > 4 KB
constexpr int kFetchErrBegin = -103;     // khong bat dau duoc yeu cau
constexpr int kFetchErrTruncated = -104; // than bi cat / rong / qua han doc
constexpr int kFetchErrLowHeap = -105;   // heap khong du de mo TLS (khong thu, de tranh lam UI doi)

struct FetchResult {
  uint32_t id;   // ma yeu cau (do caller dat), de bo ket qua tre
  int status;    // 200 = tot; ma HTTP khac (vd. 429); <= 0: loi (kFetchErr*, hoac ma am cua HTTPClient)
  size_t len;    // so byte than tra loi trong fetchBody() (chi co nghia khi status == 200)
};

bool fetchInit();                        // tao hang doi va task; false neu thieu bo nho (khi do fetchRequest luon false)
bool fetchRequest(const char* url, uint32_t id);  // false neu chua init, dang ban hoac url > 255 ky tu
bool fetchBusy();                        // task con xu ly (tu luc nhan yeu cau toi luc fetchPoll tra ket qua)
int fetchStackFree();                    // byte stack con trong thap nhat cua task; -1 neu task khong chay
bool fetchPoll(FetchResult& r);          // true mot lan khi co ket qua moi
// Bo dem than tra loi. Chi doc sau khi fetchPoll tra true va truoc fetchRequest ke tiep (task chi ghi luc dang xu ly yeu cau).
const char* fetchBody();
#endif
