# Chặng 7: công tắc ESP-NOW, kế hoạch

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Dock bật/tắt và đổi màu LED trên board ESP32-C6 Super Mini (cắm sạc riêng) qua ESP-NOW có mã hóa, quản lý thiết bị trên trang Thiết bị.

**Architecture:** Lõi thuần (sổ thiết bị, gói tin, máy trạng thái lệnh/ghép) test trên máy; `espnow.cpp` trên dock nối lõi với ESP-NOW + PSA crypto (X25519 → LMK), chạy cùng kênh với router; firmware công tắc riêng `firmware/node_espnow/`. Sổ thiết bị viết chung để chặng 8 (Zigbee) cắm thêm nguồn.

**Tech Stack:** Arduino-ESP32 4.0.0 (`esp_now.h`, `esp_wifi.h`, `psa/crypto.h`), LVGL 9.6, Preferences (NVS); host test g++.

**Spec:** `docs/superpowers/specs/2026-12-17-chang7-espnow-design.md` (đã duyệt, kèm kết quả thử nhanh). Bản thử tham chiếu: `firmware/spike_espnow_dock`, `firmware/spike_espnow_node`.

## Global Constraints
- Tối đa 7 thiết bị ESP-NOW (giới hạn peer mã hóa của core 4.0). Ghép thứ 8: dock báo "Đã đủ 7 thiết bị".
- Gói tin (little-endian, packed): `Hdr{u8 ver=1, u8 type, u16 seq}`. Kiểu: `1 PAIR_REQ{pub[32], ch}`, `2 PAIR_OK{pub[32], ch}`, `3 SET{on, color}`, `4 STATE{on, color, why}` (why: 0 định kỳ, 1 nút, 2 trả lệnh). Gói sai `ver` hoặc sai cỡ bị bỏ.
- LMK = SHA-256(bí mật X25519 || "retro-espnow-v1")[0..15]. Khóa bí mật X25519 và LMK không bao giờ ra Serial, log, `status`.
- 7 màu theo thứ tự: trắng, đỏ, cam, vàng, xanh lá, xanh dương, tím (chỉ số 0..6).
- Công tắc báo STATE định kỳ mỗi 10 s; dock coi "Không phản hồi" khi 35 s không nhận STATE.
- Lệnh SET: chờ STATE why=2 cùng seq tối đa 300 ms, gửi lại tối đa 3 lần; hết lần thì thiết bị "Không phản hồi" (giữ trạng thái cũ).
- Ghép: cửa sổ 60 s; dock hỏi "Thêm Đèn N?" (N nhỏ nhất chưa dùng), OK = thêm, giữ OK/hết 60 s = bỏ. Chỉ nhận PAIR_REQ khi cửa sổ mở.
- Công tắc: BOOT bấm < 1 s = bật/tắt; giữ ≥ 3 s = ghép (LED nháy xanh dương, tối đa 60 s); mất liên lạc 3 lần liền thì dò lại kênh 1..13.
- ESP-NOW trên dock chạy ở kênh của router; chưa nối router thì kênh lưu lần cuối (mặc định 1).
- Mọi tên hiện lên dock qua `cleanText`. `RETRO_FW` lên "0.8".
- Test: `bash tests/host/run.sh` ra "TAT CA TEST DAT".

## Review Focus
1. Router đổi kênh khi dock đang nối: dock theo kênh mới, công tắc dò lại được, không mất ghép.
2. Gói giả từ máy lạ (MAC trùng thiết bị đã ghép nhưng không mã hóa): dock bỏ qua.
3. Mất điện công tắc giữa lúc dock gửi lệnh: dock hiện "Không phản hồi", không treo vòng lặp.
4. Quên thiết bị rồi ghép lại cùng board: hoạt động, không nhân đôi trong danh sách.
5. ESP-NOW chạy cùng Wi-Fi + màn chờ + BLE: minHeap ≥ 40 KB, thông báo vẫn tới dưới 2 s.

---

### Task 26: Lõi thiết bị (sổ, gói tin, máy trạng thái)

**Files:**
- Create: `firmware/retro/src/devices.h`, `devices.cpp`, `espnmsg.h`, `espnmsg.cpp`
- Modify: `firmware/retro/src/model.h` (`Device` thêm `color`, `src`, `idx`)
- Test: `tests/host/test_devices.cpp`, `tests/host/test_espnmsg.cpp`, thêm vào `tests/host/run.sh`

**Interfaces:**
- Produces:
  - `espnmsg.h`: các struct gói ở Global Constraints; `bool espnParse(const uint8_t* d, size_t n, Msg& out)`; `size_t espnBuild(const Msg&, uint8_t* out)`.
  - `devices.h`: `struct DevRec { uint8_t mac[6]; uint8_t lmk[16]; uint8_t num; bool on; uint8_t color; uint32_t lastSeen; bool ok; }`; `class DevStore { int find(const uint8_t mac[6]) const; int add(const uint8_t mac[6], const uint8_t lmk[16]); bool forget(int i); size_t size() const; uint8_t nextNum() const; std::string blob() const; bool load(const std::string&); }` (blob có phiên bản + CRC; blob hỏng → rỗng, không crash).
  - `class CmdQueue { void send(int dev, bool on, uint8_t color, uint32_t now); void onState(int dev, uint16_t seq, uint32_t now); bool due(uint32_t now, Out& resend); }` theo luật 300 ms × 3.
  - `class PairWin { void open(uint32_t now); void onReq(mac, pub, now); bool asking() const; void accept(); void reject(); void tick(now); }`.
  - `Model`: `Device{name, on, ok, pending, icon, color, src (0 ESP-NOW), idx}`; trang Thiết bị có dòng cuối "Ghép thiết bị mới"; chi tiết thiết bị (`sub = 3`): Bật/Tắt, Đổi màu, Quên; hỏi ghép (`confirm`) "Thêm Đèn N?". `UiAct` thêm `DevToggle, DevColor, DevForget, DevPairOpen, DevPairAccept, DevPairReject`.
- [ ] **Step 1: Test** gói: parse/build khứ hồi từng kiểu; sai ver, sai cỡ, n=0 → false. Sổ: thêm 7 OK, thứ 8 → -1; `nextNum` lấp số trống sau khi quên; thêm MAC đã có → trả chỉ số cũ, cập nhật LMK; blob khứ hồi; blob cắt cụt/sai CRC → `load` false và sổ rỗng. CmdQueue: không có STATE → gửi lại đúng 3 lần cách 300 ms rồi báo hỏng; STATE seq khác bị bỏ; tràn millis. PairWin: hết 60 s tự đóng; REQ khi đóng bị bỏ. Model: Down tới "Ghép thiết bị mới" (vòng lặp), OK → DevPairOpen; OK trên thiết bị → chi tiết; Back thoát chi tiết; OK "Đổi màu" → DevColor; "Quên" hỏi lại rồi DevForget.
- [ ] **Step 2:** chạy test → FAIL.
- [ ] **Step 3:** cài đặt.
- [ ] **Step 4:** `bash tests/host/run.sh` → đạt.
- [ ] **Step 5: Commit** `Chang 7 task 26: loi thiet bi ESP-NOW (so, goi tin, lenh, ghep)`.

### Task 27: ESP-NOW trên dock, giao diện Thiết bị

**Files:**
- Create: `firmware/retro/src/espnow.h`, `espnow.cpp` (phần cứng)
- Modify: `app.cpp`, `ui.cpp`, `proto.cpp` (status `devs`), `net.cpp` (báo kênh router), `proto.h` (`RETRO_FW "0.8"`)
- Test: `tests/host/render.cpp` (ảnh `10-tb-*`), `tests/host/test_proto.cpp`

**Interfaces:**
- Consumes: Task 26.
- Produces: `bool espnStart(uint8_t ch); void espnSetChannel(uint8_t ch); void espnLoop(Model& m, uint32_t now);` Callback ESP-NOW chỉ chép gói vào hàng đợi; xử lý trong loop. Sổ lưu NVS namespace `devs` khi đổi. `status` có `"devs":[{"name","on","color","ok"}]` (không MAC/LMK).
- [ ] **Step 1: Test render** 3 giao diện: danh sách 0/1/7 thiết bị kèm chấm màu và "Không phản hồi"; dòng "Ghép thiết bị mới"; chi tiết thiết bị; "Đang chờ thiết bị… 42 s"; "Thêm Đèn 3?"; "Đã đủ 7 thiết bị". `expect` chữ, không tràn.
- [ ] **Step 2: Test proto**: `status.devs` đúng trường, không lộ khóa.
- [ ] **Step 3:** FAIL → cài đặt (theo `spike_espnow_dock`; kênh theo `WiFi.channel()` khi nối; gói từ MAC chưa ghép bỏ; PSA khởi tạo một lần).
- [ ] **Step 4:** `bash tests/host/run.sh` đạt; `firmware/retro/build.sh` biên dịch.
- [ ] **Step 5: Commit** `Chang 7 task 27: ESP-NOW tren dock, trang Thiet bi, fw 0.8`.

### Task 28: Firmware công tắc

**Files:**
- Create: `firmware/node_espnow/node_espnow.ino`, `espn.h` (chép gói từ `firmware/retro/src/espnmsg.h` bằng script `build.sh` hoặc include tương đối), `firmware/node_espnow/build.sh`
- **Interfaces:** Consumes Task 26 gói tin; luật nút, LED, NVS (`on`, `color`, `dock`, `lmk`, `ch`), dò kênh theo Global Constraints.
- [ ] **Step 1:** dựng từ `spike_espnow_node`, thêm: lưu NVS, đèn báo ghép, chống dội nút, chỉ nhận SET từ dock đã ghép.
- [ ] **Step 2:** `firmware/node_espnow/build.sh` biên dịch (FQBN `esp32:esp32:esp32c6:FlashSize=4M,CDCOnBoot=cdc,PartitionScheme=default`); `UPLOAD=/dev/ttyACMx` nạp, script tự kiểm VID 303a trước khi nạp.
- [ ] **Step 3: Commit** `Chang 7 task 28: firmware cong tac ESP-NOW`.

### Task 29: Thử thật

- [ ] **Step 1:** nạp dock (VID 1a86) và công tắc (VID 303a); ghép qua giao diện dock; đo trễ bật/tắt, đổi màu; bấm nút board → dock cập nhật ≤ 1 s.
- [ ] **Step 2:** rút điện board → "Không phản hồi" ≤ 35 s; cắm lại → trở lại, giữ màu cũ.
- [ ] **Step 3:** gói giả không mã hóa từ Super Mini với MAC của thiết bị đã ghép (bản thử nhỏ) → dock bỏ qua.
- [ ] **Step 4:** chạy cùng Wi-Fi + màn chờ phát ảnh + BLE bật: `minHeap` ≥ 40 KB; thông báo từ app tới dock < 2 s.
- [ ] **Step 5:** người dùng xác nhận bằng mắt; cập nhật `context.md`; commit.
