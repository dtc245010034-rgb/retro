# Retro Dock Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Dựng dock Retro trên ESP32-C6: 5 trang tiếng Việt, thời tiết, thông báo PC, ảnh/GIF, BLE, Zigbee và app máy tính.

**Architecture:** Firmware tách `model` (dữ liệu), `ui` (LVGL, không phụ thuộc phần cứng nên dựng được ảnh trên PC) và `board` (màn, nút, còi). App PC Python giữ cổng USB và phục vụ giao diện web cục bộ.

**Tech Stack:** arduino-esp32 4.0.0, LVGL 9, Adafruit_ST7735, ArduinoJson 7, Python 3.12, aiohttp, pyserial, pytest.

**Spec:** `docs/superpowers/specs/2026-12-03-retro-dock-design.md`

Spec gồm nhiều phần độc lập. File này viết **chi tiết chặng 0–2**. Chặng 3–9 có lộ trình ở cuối, mỗi chặng được viết kế hoạch chi tiết riêng khi tới lượt, vì chúng phụ thuộc số đo RAM của chặng 0.

## Global Constraints
- ESP32-C6, flash 16 MB, RAM 512 KB, không PSRAM. Wi-Fi chỉ 2.4 GHz.
- Màn 160×128 ngang. Nút GPIO 2 (▲), 3 (OK), 11 (▼). Còi 4. DHT 10. Đèn nền 22 (PWM 5 kHz, 8 bit, tối thiểu 5).
- Chữ Việt NFC, Be Vietnam Pro 11 / 14 / số lớn 28. Không emoji, không ô vuông lỗi.
- 3 bộ màu lấy nguyên từ `THEMES` trong `ui_demo/ui_demo.html`.
- Không chạm mật khẩu Wi-Fi của người dùng trong log, git hay chat.
- Commit sau mỗi task (người dùng đã cho phép), trên nhánh `retro-dock`. Không push. Không thêm dòng ghi công.
- Mỗi lần nạp board phải biên dịch sạch trước. Bản gốc lưu ở `~/retro-backup/desk-dock-0.1-20261203.bin`.

## Review Focus
1. Thông báo rất dài, toàn chữ có dấu: cuộn được, không tràn khung (Task 5).
2. Chữ dạng NFD, emoji, byte UTF-8 hỏng: hiện sạch hoặc bỏ qua, không treo (Task 3).
3. DHT đọc lỗi: hiện `--`, JSON không có số giả (Task 4, 5).
4. Giữ OK khi đang ở trang ngoài cùng hoặc bấm nhiều nút cùng lúc: không kẹt (Task 4).
5. Mất điện lúc lưu cài đặt, hoặc giá trị lưu ngoài phạm vi: về mặc định của mục đó (Task 6).

## Cấu trúc file
| File | Việc |
|---|---|
| `firmware/spike_radio/spike_radio.ino` | Thử sức chứa, xóa sau chặng 0 |
| `firmware/retro/partitions.csv` | Phân vùng riêng |
| `firmware/retro/src/text.{h,cpp}` | Lọc chữ Việt |
| `firmware/retro/src/model.{h,cpp}` | Trạng thái, điều hướng |
| `firmware/retro/src/ui.{h,cpp}`, `theme.{h,cpp}`, `fonts/` | 5 trang LVGL |
| `firmware/retro/src/board.{h,cpp}` | Màn, nút, đèn, còi, DHT |
| `firmware/retro/src/settings.{h,cpp}` | Lưu cài đặt vào NVS |
| `firmware/retro/retro.ino` | Ghép các phần, lệnh JSON |
| `tests/host/` | Test C++ và dựng ảnh màn hình trên PC |
| `mockup/` | Mockup cho người dùng duyệt |

---

## Chặng 0: thử sức chứa

### Task 1: Wi-Fi + BLE + Zigbee + LVGL + HTTPS cùng chạy

**Files:** Create `firmware/spike_radio/spike_radio.ino`, `firmware/retro/partitions.csv` (chép sang thư mục spike)

**Interfaces:** Produces: `partitions.csv` và bảng số đo ghi vào `context.md`.

- [ ] **Step 1:** Viết `partitions.csv` (đã sửa sau Task 1: `nvs` 128 KB đặt cuối, bỏ `zb_storage`/`zb_fct` vì core 4.0.0 lưu Zigbee trong `nvs`; khoảng trống 0x9000 để không dùng):
```
otadata,data,ota,0xe000,0x2000
app0,app,ota_0,0x10000,0x400000
app1,app,ota_1,0x410000,0x400000
storage,data,littlefs,0x810000,0x7C0000
nvs,data,nvs,0xFD0000,0x20000
coredump,data,coredump,0xFF0000,0x10000
```
- [ ] **Step 2:** Sao lưu cả vùng 10 MB `ffat` đang có trên board (`read-flash 0x610000 0x9F0000`), vì phân vùng mới sẽ ghi đè nó. Báo người dùng trước khi ghi.
- [ ] **Step 3:** Cài thư viện `lvgl` 9.x bằng arduino-cli. Viết sketch chạy: LVGL với 2 bộ đệm 160×16, Wi-Fi STA, Zigbee coordinator kênh 25 (`Zigbee.role(ZIGBEE_COORDINATOR)` trước `Zigbee.begin()`), BLE quảng bá "Retro", tải Open-Meteo qua HTTPS mỗi 30 s. SSID và mật khẩu nhập qua Serial bởi người dùng, lưu NVS, không in ra. Mỗi 5 s in `{"heap":..,"min":..,"block":..}` (trống, thấp nhất, khối liền lớn nhất).
- [ ] **Step 4:** Biên dịch với `ZigbeeMode=zczr,FlashSize=16M,PartitionScheme=custom`. Expected: app dưới 4 MB.
- [ ] **Step 5:** Chạy 30 phút. Expected: `min` ≥ 40960, không có dòng `rst:` mới, HTTPS thành công ≥ 95%.
- [ ] **Step 6:** Ghi số đo vào `context.md`. **Không đạt thì dừng**, làm theo thứ tự trong spec mục 8 và báo người dùng.

---

## Chặng 1: mockup

### Task 2: Mockup dock và app

**Files:** Create `mockup/dock.html`, `mockup/app.html`, `mockup/assets/` (ảnh nền, font, `LICENSES.txt`)

- [ ] **Step 1:** `dock.html`: 5 trang, màn chờ, 3 bộ màu, 160×128 phóng 3 lần, bấm được 3 nút (giữ OK = quay lại). Dựa trên `ui_demo.html`.
- [ ] **Step 2:** `app.html`: 6 màn trong spec mục 5 với dữ liệu giả. Nền ảnh rừng sương mờ giấy phép tự do, ghi nguồn vào `LICENSES.txt`.
- [ ] **Step 3:** Chụp ở 1280×800 và 1600×900, kiểm tra không chữ nào bị cắt hay đè.
- [ ] **Step 4:** **Người dùng duyệt** cả hai. Chưa duyệt thì không sang Task 5.

---

## Chặng 2: lõi dock

### Task 3: Lọc chữ Việt

**Files:** Create `firmware/retro/src/text.{h,cpp}`, `tests/host/test_text.cpp`, `tests/host/run.sh`

**Interfaces:** Produces: `std::string cleanText(const std::string& in, size_t maxBytes);`

- [ ] **Step 1: Viết test** (`run.sh` biên dịch bằng `g++ -std=c++17` rồi chạy)
```cpp
assert(cleanText("Tiếng Việt", 100) == "Tiếng Việt");
assert(cleanText("ế", 100) == "ế");          // NFD -> NFC
assert(cleanText("Chào 🌿 bạn", 100) == "Chào bạn");      // bỏ emoji, gộp khoảng trắng
assert(cleanText("a\xff" "b", 100) == "ab");              // UTF-8 hỏng
assert(cleanText("ạạ", 4) == "ạ");                        // không cắt giữa ký tự
assert(cleanText("a\nb", 100) == "a\nb");
```
- [ ] **Step 2:** Run `bash tests/host/run.sh`. Expected: FAIL, chưa có `cleanText`.
- [ ] **Step 3:** Viết `cleanText`: bảng ghép dấu cho 134 chữ Việt, giữ ASCII in được, `\n`, chữ Việt và `… – — “ ” ‘ ’ • ° €`.
- [ ] **Step 4:** Run lại. Expected: PASS.

### Task 4: Trạng thái và điều hướng

**Files:** Create `firmware/retro/src/model.{h,cpp}`, `tests/host/test_model.cpp`

**Interfaces:**
- Consumes: `cleanText`.
- Produces:
```cpp
enum class Page { Home, Weather, Notify, Devices, Settings };
enum class Key { Up, Ok, Down, Back };            // Back = giữ OK 600 ms
struct Notification { std::string app, sender, body; uint32_t at; bool read; };
struct Settings { uint8_t brightness=200, theme=0, clock=0; uint16_t idleSec=60; bool sound=true; float tempOffset=0; };
struct Model {
  Page page=Page::Home; bool inside=false; int sel=0; bool idle=false;
  float temp=NAN, hum=NAN; std::deque<Notification> notes; Settings cfg; uint32_t lastInput=0;
  void press(Key k, uint32_t now);
  void addNote(Notification n, uint32_t now);      // tối đa 20, mới nhất trước
  void tick(uint32_t now);                         // vào chờ
  int unread() const;
};
```
- [ ] **Step 1: Viết test:** `Down` từ Home sang Weather; `Up` từ Home về Settings; `Ok` đặt `inside=true`; `Back` đặt `inside=false`; `Back` khi `inside==false` về Home; khi `idle`, `press` đầu chỉ bỏ `idle` và giữ nguyên trang; `addNote` 25 lần còn 20 và `unread()==20`; `addNote` đặt `page==Notify` và `idle==false`; `idleSec=0` không bao giờ chờ; `tick` đúng khi `now` tràn 32 bit.
- [ ] **Step 2:** Run. Expected: FAIL.
- [ ] **Step 3:** Viết `model.cpp`.
- [ ] **Step 4:** Run. Expected: PASS.

### Task 5: Giao diện LVGL và ảnh chụp trên PC

**Files:** Create `firmware/retro/src/ui.{h,cpp}`, `theme.{h,cpp}`, `fonts/`, `lv_conf.h`, `tests/host/render.cpp`, `tests/host/out/`

**Interfaces:** Consumes: `Model`. Produces: `void uiInit(); void uiSync(const Model& m, uint32_t now);`

- [ ] **Step 1:** Tạo font bằng `lv_font_conv` (4 bpp) từ Be Vietnam Pro: ASCII, chữ Việt và ký tự ở Task 3. Cỡ 28 chỉ gồm `0-9 : . , - °`. Kèm giấy phép OFL.
- [ ] **Step 2: Viết test dựng ảnh:** 5 trang × 3 màu × 2 bộ dữ liệu (thường, dài nhất) ra 30 PNG. Duyệt cây đối tượng: không `lv_label` nào vượt khung cha hoặc chồng lên label cùng cấp. Dữ liệu dài nhất có tên app 40 ký tự, nội dung 500 ký tự có dấu. Có trường hợp `temp=NAN` phải hiện `--`. Thêm một ảnh in đủ 134 chữ Việt và kiểm tra font có glyph cho từng chữ.
- [ ] **Step 3:** Run `bash tests/host/run.sh`. Expected: FAIL.
- [ ] **Step 4:** Viết `theme` và `ui` theo mockup đã duyệt.
- [ ] **Step 5:** Run. Expected: PASS, và xem tận mắt 30 ảnh.

### Task 6: Phần cứng, lưu cài đặt, ghép vào `retro.ino`

**Files:** Create `firmware/retro/src/board.{h,cpp}`, `settings.{h,cpp}`; Modify `firmware/retro/retro.ino`; Test `tests/host/test_settings.cpp`, `tests/device/test_usb.py`

**Interfaces:**
- Consumes: `Model`, `uiInit`, `uiSync`.
- Produces: `Settings sanitize(Settings s); Settings loadSettings(); void saveSettings(const Settings&); void boardInit(); bool boardKey(Key& out, uint32_t now); void boardBacklight(uint8_t v); void boardBeep(uint16_t ms); void boardSense(float& t, float& h);`
- Giao thức: `{"id":7,"cmd":"..."}` trả `{"id":7,"ok":true,...}` hoặc `{"id":7,"ok":false,"err":"..."}`. Lệnh: `hello`, `status`, `notify{app,sender,body,beep}`, `set{...Settings}`, `beep{ms}`.

- [x] **Step 1: Test `sanitize`:** `brightness=0` thành 5; `theme=9` thành 0; `clock=9` thành 0; `tempOffset=50` thành 0; `idleSec=7` thành 60 (chỉ nhận 0/30/60/300).
- [x] **Step 2: Test trên board** (pytest + pyserial; đã viết `tests/device/`, đã chạy với giả lập trên máy, **chưa chạy trên board**): `hello` trả `fw=="0.4"`; `set brightness` rồi reset, `status` vẫn giữ; JSON hỏng trả `ok:false`; dòng 5000 ký tự không làm treo, `status` sau đó vẫn trả lời; DHT lỗi thì `temp` là `null`.
- [x] **Step 3:** Chạy cả hai. Expected: FAIL. (Test host thấy FAIL trước khi viết code.)
- [x] **Step 4:** Viết `board`, `settings`, ghép `retro.ino` (thêm `keys`, `proto`, `app`). Dòng dài quá 2048 byte thì bỏ tới hết dòng và báo lỗi. Cài đặt lưu sau 2 s không đổi để đỡ mòn flash. Còi lúc nghỉ ở LOW.
- [ ] **Step 5:** Biên dịch, nạp, chạy test. Expected: PASS. (Biên dịch và test host đã PASS 2026-12-05; còn nạp + `pytest tests/device`.)
- [ ] **Step 6:** **Người dùng xác nhận:** chữ, màu, 3 nút, giữ OK, độ sáng.
- [ ] **Step 7:** Cập nhật `context.md`, xóa `firmware/spike_radio`.

---

## Lộ trình chặng 3–9 (viết chi tiết khi tới lượt)
| Chặng | Kết quả bạn thấy | Điều kiện đạt | Cần từ bạn |
|---|---|---|---|
| 3. Wi-Fi, giờ, thời tiết | Dock hiện thời tiết nơi bạn chọn, kể cả khi PC tắt | Rút Wi-Fi 10 phút rồi tự nối lại; sai mật khẩu báo rõ | Nhập mật khẩu "402" |
| 4. App Linux, thông báo | App nền rừng, bật từng app, thông báo hiện lên dock | App chưa bật không bao giờ lọt sang dock; rút cắm USB tự nối lại | Chọn app muốn nhận |
| 5. Ảnh/GIF qua USB, màn chờ | Kéo thả ảnh vào app là dock phát | Rút dây giữa chừng không hỏng ảnh cũ; đầy bộ nhớ báo rõ; CRC32 đúng | Vài ảnh/GIF thử |
| 6. BLE và trang điện thoại | Đổi ảnh từ Chrome Android bằng mã 6 số | Sai mã bị từ chối; BLE tự tắt sau 3 phút; Wi-Fi vẫn chạy | Đồng ý bật GitHub Pages |
| 7. Thiết bị ESP-NOW | Board ESP32 tự làm (công tắc, cảm biến) hiện trong trang Thiết bị, bật/tắt từ dock và app | Ghép được 2 board; rút điện một board thì hiện "Không phản hồi"; gói từ board chưa ghép bị từ chối; Wi-Fi và thông báo vẫn chạy | 1–2 board ESP32 bất kỳ, chọn thiết bị con đầu tiên |
| 8. Zigbee | Ghép, đặt tên, bật/tắt từ dock và app | Mất thiết bị thì hiện "Không phản hồi" | Mua ESP32-C6 hoặc H2 |
| 9. Windows, đóng gói | App chạy trên Windows, dock chạy 24 giờ | Không tự reset, RAM không tụt dần | Máy Windows để thử |

Zigbee được nạp sẵn trong chặng 0 để chắc chắn đủ chỗ, dù chặng 8 mới dùng. ESP-NOW (thêm 2026-12-05) dùng chung radio Wi-Fi, chưa đo trong chặng 0: đo ở chặng 7.
