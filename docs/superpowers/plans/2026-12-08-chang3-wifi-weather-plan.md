# Chặng 3: Wi-Fi, giờ, thời tiết — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Dock tự nối Wi-Fi, tự lấy giờ và thời tiết nơi người dùng chọn, vẫn chạy khi PC tắt; Wi-Fi quản lý được trên dock và qua USB.

**Architecture:** Giữ cách tách của fw 0.4. Phần thuần túy (máy trạng thái Wi-Fi, đọc JSON Open-Meteo, bảng mã thời tiết, định dạng giờ) nằm trong file riêng và test trên máy. Phần chạm radio (`WiFi`, `NetworkClientSecure`, `configTime`) chỉ nằm trong `net.cpp`, chạy trong vòng lặp không chặn. HTTPS chạy trên một task FreeRTOS riêng để vẽ màn không bị đứng.

**Tech Stack:** arduino-esp32 4.0.0, LVGL 9.6, ArduinoJson 7, Preferences (NVS), pytest + pyserial.

**Spec:** `docs/superpowers/specs/2026-12-03-retro-dock-design.md` (mục "Mạng và thời tiết", trang Thời tiết, Cài đặt > Wi-Fi). Kế hoạch tổng: `docs/superpowers/plans/2026-12-03-retro-dock-plan.md` (lộ trình chặng 3).

## Global Constraints
- Tất cả ràng buộc chung của kế hoạch tổng vẫn áp dụng (C6 không PSRAM, chữ Việt NFC, commit mỗi task, không push, không dòng ghi công).
- **Mật khẩu Wi-Fi không bao giờ** xuất hiện trong log, `status`, sự kiện, git, test hay chat. `dock.py` hỏi mật khẩu bằng `getpass`. Mật khẩu lưu NVS namespace `wifi` (flash chưa mã hóa: ghi rõ trong `context.md`).
- Wi-Fi chỉ 2.4 GHz. Lưu tối đa **5 mạng**. SSID 1–32 byte, mật khẩu rỗng (mạng mở) hoặc 8–63 ký tự.
- Thời tiết: Open-Meteo qua HTTPS, kiểm chứng chỉ bằng `useBuiltinCACertBundle()`, **không** `setInsecure`. Lấy **15 phút** một lần; lỗi thì thử lại sau 1, 2, 4, 8 phút (tối đa 15). Mất mạng giữ số cũ kèm giờ cập nhật.
- Giờ: NTP (`pool.ntp.org`, `time.google.com`), múi giờ Việt Nam `ICT-7`. PC gửi giờ qua lệnh `time` khi cắm; nguồn nào mới hơn thì dùng.
- Khu vực mặc định: Hà Nội (21.03, 105.85). Đổi bằng `set` (app chặng 4 sẽ có ô tìm kiếm).
- Mọi chuỗi từ mạng (tên mạng, tên khu vực, mô tả) qua `cleanText` trước khi vào `Env`.
- Còn ≥ 40 KB heap thấp nhất khi HTTPS đang chạy (đo trên board).
- Phiên bản fw: **0.5**.

## Review Focus
1. **Router tắt 10 phút rồi bật lại:** dock tự nối lại không cần thao tác, trang Thời tiết giữ số cũ kèm "Cập nhật 09:30" trong lúc mất mạng (Task 7, 9, 11).
2. **Sai mật khẩu và mạng không trả lời là hai lỗi khác nhau:** sai mật khẩu báo "Sai mật khẩu" (mã 15/202/204), không thấy mạng báo "Không thấy mạng" (201), còn lại "Không nối được" + dòng "Mã lỗi N". Không kết luận sai mật khẩu từ mã 0/36 (đã gặp ở chặng 0) (Task 7).
3. **Open-Meteo trả lỗi, HTTP 429, JSON thiếu trường hoặc bị cắt:** giữ số cũ, không hiện số 0 giả, không treo (Task 9).
4. **Chưa có NTP nhưng PC đã gửi giờ, hoặc ngược lại; qua nửa đêm:** giờ và thứ/ngày đúng (Task 8).
5. **SSID có dấu, emoji hoặc đủ 32 byte; mạng mở không mật khẩu:** lưu, hiện và nối được, không tràn khung trên dock (Task 7, 10).

---

### Task 7: Quản lý Wi-Fi

**Files:**
- Create: `firmware/retro/src/wifimgr.{h,cpp}` (thuần túy), `firmware/retro/src/net.{h,cpp}` (radio)
- Modify: `proto.cpp`, `app.cpp`, `model.h` (`Env`), `tools/dock.py`
- Test: `tests/host/test_wifimgr.cpp`, `tests/host/test_proto.cpp`, `tests/device/test_wifi.py`

**Interfaces:**
- Produces (thuần túy):
  ```cpp
  struct WifiNet { std::string ssid, pass; };
  enum class WifiState : uint8_t { Off, NoSaved, Connecting, Connected, Failed };
  enum class WifiErr : uint8_t { None, BadPass, NoAp, Other };
  WifiErr classifyReason(int reason);                // 15/202/204 -> BadPass, 201 -> NoAp, 0 -> None, khac -> Other
  class WifiMgr {                                     // khong cham radio; net.cpp doc action() roi lam
   public:
    enum class Act : uint8_t { None, Begin, Disconnect };
    bool add(const std::string& ssid, const std::string& pass);  // false neu sai do dai; trung ssid thi thay; day 5 thi bo mang cu nhat
    bool forget(const std::string& ssid);
    void setEnabled(bool on, uint32_t now);
    void onConnected(uint32_t now);
    void onDisconnected(int reason, uint32_t now);
    Act tick(uint32_t now);                           // tra Begin kem target() khi den luot thu
    const WifiNet* target() const;
    WifiState state() const; WifiErr lastErr() const; int lastReason() const;
    const std::vector<WifiNet>& nets() const;
  };
  ```
- Thứ tự thử: mạng vừa nối thành công gần nhất trước, rồi lần lượt; mỗi mạng chờ 20 s; hết vòng thì nghỉ 30 s, 60 s, rồi 120 s mỗi vòng. Sai mật khẩu 2 lần liên tiếp thì bỏ mạng đó khỏi vòng cho tới khi `add` lại.
- `Env` thêm: `std::string ssid, ip; int rssi = 0; WifiState wst; WifiErr werr;` (`bars` tính từ rssi: ≥ -60 → 3, ≥ -70 → 2, ≥ -80 → 1).
- Lệnh USB:
  - `wifi_add{ssid,pass}` → `ok`; `wifi_forget{ssid}`; `wifi_list` → `{"nets":["Dog","402"]}` (chỉ SSID).
  - `wifi_scan` → trả `ok` ngay, sau đó sự kiện `{"evt":"scan","nets":[{"ssid":..,"rssi":..,"open":bool}]}`.
  - `set{wifi:false|true}` bật tắt (lưu NVS như cài đặt khác).
  - `status` thêm `"wifi":{"state":"connected","ssid":..,"ip":..,"rssi":..,"err":"badpass","reason":15}`.
  - Sự kiện `{"evt":"wifi","state":..,"reason":N}` mỗi lần đổi trạng thái.
- `dock.py wifi add <ssid>` hỏi mật khẩu bằng `getpass` (Enter rỗng = mạng mở); `dock.py wifi list|forget <ssid>|scan`.

- [ ] **Step 1: Test `WifiMgr` và `classifyReason`** trong `tests/host/test_wifimgr.cpp`: `classifyReason(15)==BadPass`, `(202)`, `(204)` BadPass; `(201)==NoAp`; `(36)==Other`; `add` SSID 33 byte → false; mật khẩu 7 ký tự → false; mật khẩu rỗng → true; thêm mạng thứ 6 → còn 5, mạng cũ nhất bị bỏ; `add` trùng SSID thay mật khẩu, không tăng số mạng; không có mạng → `NoSaved`, `tick` trả `None`; một mạng, `tick(0)` → `Begin`, không `onConnected` trong 20 s → `tick(20000)` sang mạng kế; hết vòng → không `Begin` trước 30 s; `onDisconnected(15)` hai lần cho cùng mạng → mạng đó không còn được thử; `setEnabled(false)` → `Disconnect`, `state()==Off`.
- [ ] **Step 2: Test lệnh** trong `test_proto.cpp`: `wifi_add` thiếu ssid → `ok:false`; `wifi_list` không bao giờ chứa chuỗi mật khẩu (kiểm bằng cách thêm mạng có mật khẩu `"matkhau123"` rồi tìm chuỗi đó trong mọi câu trả lời và trong `status`).
- [ ] **Step 3:** Chạy `bash tests/host/run.sh`. Expected: FAIL (chưa có `wifimgr`).
- [ ] **Step 4:** Viết `wifimgr.cpp`, `net.cpp` (sự kiện `WiFi.onEvent` chỉ ghi vào hàng đợi; xử lý trong `appLoop`), NVS namespace `wifi` (khóa `n` = số mạng, `s0..s4`, `p0..p4`), lệnh trong `proto.cpp`, `dock.py`.
- [ ] **Step 5:** Chạy test host. Expected: PASS. Biên dịch sạch.
- [ ] **Step 6:** Commit.

### Task 8: Giờ

**Files:** Create `firmware/retro/src/clock.{h,cpp}` (thuần túy); Modify `net.cpp`, `proto.cpp`, `app.cpp`; Test `tests/host/test_clock.cpp`

**Interfaces:**
- Produces:
  ```cpp
  struct LocalTime { int minutes; int dow; int day, month, year; };   // dow 0 = Chu nhat
  LocalTime toLocal(int64_t epochUtc);                                   // co dinh UTC+7, khong doi gio mua
  std::string dateLabel(const LocalTime& t);                             // "T5 3/12", Chu nhat "CN 7/12"
  class TimeSource {  // chon nguon moi nhat
   public:
    void fromNtp(int64_t epoch, uint32_t now); void fromPc(int64_t epoch, uint32_t now);
    bool valid() const; int64_t epochAt(uint32_t now) const;  // dung millis() noi suy giua hai lan dong bo
  };
  ```
- Lệnh `time{epoch}` (giây UTC). `set clock` 0/1 (24 giờ/12 giờ) đã có, UI dùng sẵn.

- [ ] **Step 1: Test:** `toLocal(1765126800)` là 0:00 ngày 8/12/2025 (thứ Hai), `dow==1`; `toLocal` của 16:59:59 UTC ngày 31/12 → 23:59 ngày 31/12, 17:00:00 UTC → 0:00 ngày 1/1 năm sau; năm nhuận 29/2/2028; `dateLabel` thứ Năm 3/12 → `"T5 3/12"`; `TimeSource` chưa có nguồn → `valid()==false`; `fromPc` rồi 1000 ms sau `epochAt` tăng đúng 1 s; `fromNtp` sau `fromPc` thì dùng NTP; `millis()` tràn qua 0 vẫn tính đúng.
- [ ] **Step 2:** Chạy. Expected: FAIL.
- [ ] **Step 3:** Viết `clock.cpp`; `net.cpp` gọi `configTime(0,0,...)` khi có mạng, đọc `time()` khi `sntp` báo xong; mỗi giây cập nhật `Env.minutes`, `Env.date`.
- [ ] **Step 4:** Chạy. Expected: PASS. Commit.

### Task 9: Thời tiết

**Files:** Create `firmware/retro/src/weather.{h,cpp}` (thuần túy), `firmware/retro/src/fetch.{h,cpp}` (task HTTPS); Modify `settings.{h,cpp}`, `proto.cpp`, `app.cpp`; Test `tests/host/test_weather.cpp`, `tests/host/data/openmeteo_*.json`

**Interfaces:**
- Produces:
  ```cpp
  struct WxCode { WxIcon icon; const char* desc; };
  WxCode wmo(int code);   // bang WMO -> icon + mo ta tieng Viet ("Nắng", "Ít mây", "Nhiều mây", "Sương mù", "Mưa phùn", "Mưa", "Mưa rào", "Dông"...)
  std::string openMeteoUrl(float lat, float lon);   // current=temperature_2m,weather_code,wind_speed_10m,precipitation_probability
                                                    // &daily=weather_code,temperature_2m_max,temperature_2m_min&forecast_days=4&timezone=Asia%2FHo_Chi_Minh
  bool parseOpenMeteo(const char* json, size_t len, Weather& out);  // false: giu nguyen out; true: dien du, valid=true
  ```
- `Settings` thêm `float lat = 21.03f, lon = 105.85f; std::string city = "Hà Nội";` (`set{lat,lon,city}`: lat ∈ [-90,90], lon ∈ [-180,180], city qua `cleanText` tối đa 24 byte; sai → `bad value` như 0.4.1). Đổi khu vực thì lấy lại ngay.
- `fetch`: task FreeRTOS stack 8 KB, nhận yêu cầu qua hàng đợi, đọc body tối đa 4 KB vào bộ đệm tĩnh, trả kết quả qua hàng đợi; `appLoop` gọi `parseOpenMeteo` và đặt `Weather.updated = "HH:MM"`. Ngày 1–3 của `daily` (bỏ hôm nay) vào `days[3]`, `dow` dạng "T6", "T7", "CN".

- [ ] **Step 1: Test:** lưu 3 mẫu JSON thật của Open-Meteo vào `tests/host/data/` (trời nắng, mưa, có `weather_code` 95); parse đúng nhiệt độ làm tròn, icon, mô tả, 3 ngày; JSON cắt ngang ở giữa → `false`, `out` giữ nguyên số cũ; thiếu `daily` → `false`; `{"error":true,"reason":"..."}` → `false`; `wmo(3)` là Cloud/"Nhiều mây", `wmo(61)` Rain/"Mưa", `wmo(95)` Rain/"Dông", mã lạ `wmo(7)` → Cloud/"Không rõ"; `openMeteoUrl(21.03,105.85)` chứa `latitude=21.03&longitude=105.85`.
- [ ] **Step 2:** Chạy. Expected: FAIL.
- [ ] **Step 3:** Viết `weather.cpp`, `fetch.cpp`, lịch lấy (15 phút; lỗi thì 1, 2, 4, 8, 15 phút), `set` khu vực.
- [ ] **Step 4:** Chạy. Expected: PASS. Biên dịch sạch. Commit.

### Task 10: Giao diện Wi-Fi và thời tiết

**Files:** Modify `firmware/retro/src/ui.cpp`, `model.{h,cpp}`; Test `tests/host/test_model.cpp`, `tests/host/render.cpp`

**Interfaces:**
- Consumes: `Env` của Task 7–9.
- Cài đặt > Wi-Fi (trang con, 3 nút): dòng trạng thái ("Đã nối Dog", "Đang nối…", "Sai mật khẩu", "Không thấy mạng", "Wi-Fi tắt"), sóng (vạch), IP; mục "Bật/tắt Wi-Fi"; danh sách mạng đã lưu (chọn = nối mạng đó ngay; giữ OK trên một mạng mở hỏi "Quên mạng này?" Có/Không); dòng cuối "Thêm mạng: dùng app máy tính".
- Trang Thời tiết khi dữ liệu cũ hơn 30 phút: hiện "Cập nhật 09:30" thay cho "Gió".
- Dùng "…" (U+2026) thay "..." ở mọi chuỗi UI (việc còn treo từ Task 5).

- [ ] **Step 1: Test `Model`:** vào Cài đặt > Wi-Fi, ▼ đi qua đủ mục, OK trên "Bật/tắt" gọi lại `settingsChanged`; giữ OK trên mạng → hiện hỏi; chọn "Không" → danh sách giữ nguyên; giữ OK ở trang con → về Cài đặt.
- [ ] **Step 2: Ảnh dựng:** thêm cảnh vào `render.cpp`: đã nối, đang nối, sai mật khẩu, Wi-Fi tắt, 5 mạng có SSID 32 byte có dấu, thời tiết cũ có "Cập nhật"; kiểm cây (tràn, chồng, glyph thiếu) như Task 5.
- [ ] **Step 3:** Chạy. Expected: FAIL.
- [ ] **Step 4:** Viết trang con và sửa trang Thời tiết.
- [ ] **Step 5:** Chạy. Expected: PASS, 0 lỗi kiểm cây. Commit. Gửi người dùng ảnh dựng các cảnh mới để duyệt.

### Task 11: Trên board

**Files:** Modify `tests/device/test_wifi.py`, `context.md`

- [ ] **Step 1:** Nạp fw 0.5 (kiểm cổng là dock CH343 `1a86`, không phải Super Mini `303a`).
- [ ] **Step 2:** **Người dùng tự gõ** mật khẩu: `dock.py wifi add 402`. `pytest tests/device` đạt; `test_wifi.py` kiểm: nối trong 30 s; `status.wifi.ip` khác rỗng; thời tiết `valid` trong 60 s; giờ đúng ±2 s so với máy; `wifi_list` không chứa mật khẩu; heap thấp nhất ≥ 40 KB sau 3 lần lấy thời tiết.
- [ ] **Step 3: Sai mật khẩu:** thêm mạng thử với mật khẩu sai → sau tối đa 2 lần, `err=="badpass"`, dock hiện "Sai mật khẩu"; mạng đúng vẫn nối được.
- [ ] **Step 4: Người dùng tắt router 10 phút** (hoặc tắt điểm phát): trang Thời tiết giữ số cũ, hiện "Cập nhật"; bật lại → tự nối trong 3 phút, thời tiết mới trong 1 phút sau đó. Rút USB cắm sạc điện thoại: giờ và thời tiết vẫn chạy.
- [ ] **Step 5:** Chạy 30 phút: không reset, heap không tụt dần. **Người dùng xác nhận** trang Wi-Fi và Thời tiết trên dock.
- [ ] **Step 6:** Cập nhật `context.md`, sổ tiến độ, commit.
