// Thoi tiet (thuan tuy, khong Arduino): bang ma WMO, URL Open-Meteo, doc JSON, lich lay du lieu.
// Phan HTTPS nam o fetch.{h,cpp} (chi tren board).
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include "model.h"

struct WxCode { WxIcon icon; const char* desc; };
// Ma WMO -> icon + mo ta tieng Viet. Ma la (khong co trong bang) -> Cloud / "Khong ro".
WxCode wmo(int code);

// https://api.open-meteo.com/v1/forecast?latitude=..&longitude=..&current=...&daily=...&forecast_days=4&timezone=Asia%2FHo_Chi_Minh
// Toa do in 2 chu so thap phan (~1 km).
std::string openMeteoUrl(float lat, float lon);

// Doc tra loi Open-Meteo. false: JSON hong/cat ngang/thieu truong/{"error":true,...} va `out` giu nguyen.
// true: dien temp, rain, wind, icon, desc, days[3] (ngay 1..3 cua "daily", bo hom nay) va valid = true.
// Khong dung city va updated (caller dat). precipitation_probability co the null o Open-Meteo: coi nhu 0 %;
// nhiet do, ma thoi tiet, gio va 3 ngay du bao thi bat buoc, thieu la false (khong bao gio hien so 0 gia).
bool parseOpenMeteo(const char* json, size_t len, Weather& out);

// "HH:MM" tu so phut ke tu 0:00 (ngoai 0..1439 -> chuoi rong).
std::string hhmm(int minutes);

// Lich lay thoi tiet (xem them WxFlow ben duoi): 15 phut mot lan; loi thi thu lai sau 1, 2, 4, 8 phut roi 15 phut.
// "Den han" duoc chot lai (khong phu thuoc so sanh co dau sau khi millis qua lau).
class WxSchedule {
 public:
  static constexpr uint32_t kOkMs = 15u * 60000u;
  static uint32_t backoffMs(int fails);  // fails >= 1: 1, 2, 4, 8, 15 phut
  void requestNow() { immediate_ = true; fails_ = 0; }  // doi khu vuc: lay lai ngay
  bool due(uint32_t now);        // goi moi vong lap; true cho den khi onResult
  void onResult(bool ok, uint32_t now);
  int fails() const { return fails_; }

 private:
  bool immediate_ = true;  // lan dau: lay ngay khi co mang
  uint32_t at_ = 0;
  int fails_ = 0;
};

// Dieu phoi mot yeu cau thoi tiet (thuan tuy, test tren may): ma yeu cau, khu vuc, han chot, ket qua tre/cu.
//  - Khu vuc so theo 0,01 do (cung do chinh xac voi URL); chi doi ten thanh pho thi KHONG lay lai.
//  - Doi khu vuc luc yeu cau dang bay: ket qua khi ve bi bo (khu vuc cu), lay lai ngay.
//  - Qua kDeadlineMs ma chua co ket qua: coi la loi (lui lich); ket qua ve tre co ma cu nen bi bo.
class WxFlow {
 public:
  static constexpr uint32_t kDeadlineMs = 60000;
  WxSchedule sched;
  bool setRegion(float lat, float lon);        // goi moi vong; true dung mot lan khi khu vuc (lam tron 0,01 do) doi
  bool timedOut(uint32_t now);                 // goi moi vong; true mot lan khi qua han (da ghi nhan loi)
  bool shouldSend(uint32_t now, bool canFetch);  // den han, khong dang bay, canFetch (co mang, co gio, tang fetch ranh)
  uint32_t nextId() const { return id_ + 1; }  // ma cho yeu cau sap gui
  uint32_t sent(uint32_t now);                 // goi sau khi gui duoc (dung nextId()); tra ma do
  bool accept(uint32_t id);                    // ket qua ma id: true = hop le, can parse roi finish(); false = bo qua
  void finish(bool ok, uint32_t now) { inflight_ = false; sched.onResult(ok, now); }
  bool inflight() const { return inflight_; }

 private:
  bool regionKnown_ = false, inflight_ = false, stale_ = false;
  int lat100_ = 0, lon100_ = 0;
  uint32_t id_ = 0, deadline_ = 0;
};
