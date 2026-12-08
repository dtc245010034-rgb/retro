// Lay du lieu qua HTTPS (chi tren board): mot task FreeRTOS rieng (stack 8 KB), giao tiep bang hang doi.
// appLoop khong bao gio bi chan: fetchRequest() chi bo yeu cau vao hang doi, fetchPoll() chi xem ket qua.
// Kiem chung chi may chu bang bo CA Mozilla cua core (useBuiltinCACertBundle), khong bao gio setInsecure.
// Than tra loi toi da 4 KB vao mot bo dem tinh (khong cap phat heap them); luon co NUL o cuoi.
#pragma once
#ifdef ARDUINO
#include <cstddef>

constexpr size_t kFetchBodyMax = 4096;

struct FetchResult {
  int status;    // 200 = tot; ma HTTP khac (vd. 429); <= 0: loi (xem fetch.cpp: -1 chua co gio he thong, -2 than > 4 KB,
                 //   -3 khong bat dau duoc, -4 bi cat/qua han, con lai la ma loi cua HTTPClient)
  size_t len;    // so byte than tra loi trong fetchBody() (chi co nghia khi status == 200)
};

void fetchInit();                        // tao hang doi va task (goi mot lan)
bool fetchRequest(const char* url);      // false neu dang ban hoac url > 255 ky tu
bool fetchPoll(FetchResult& r);          // true mot lan khi co ket qua moi
// Bo dem than tra loi. Chi doc sau khi fetchPoll tra true va truoc fetchRequest ke tiep (task chi ghi luc dang xu ly yeu cau).
const char* fetchBody();
#endif
