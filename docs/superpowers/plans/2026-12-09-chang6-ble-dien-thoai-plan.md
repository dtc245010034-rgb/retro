# Chặng 6: gửi ảnh từ điện thoại qua Bluetooth, kế hoạch

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Người dùng mở trang web trên Chrome Android, nối Bluetooth với dock (ghép mã 6 số hiện trên màn dock), chọn ảnh/GIF, cắt khung, xem trước, gửi lên màn chờ; xóa, đổi thứ tự.

**Architecture:** Dock bật BLE (NimBLE, thư viện `BLE` của core 4.0) chỉ khi ở trang Cài đặt → "Ảnh từ điện thoại". Đường BLE chở đúng các dòng JSON `img_*` của chặng 5: điện thoại ghi dòng lệnh thành gói ≤ 244 byte vào đặc tính RX, dock ghép dòng bằng `LineReader`, gọi `handleLine` như USB, trả lời qua Notify TX cắt gói ≤ 244 byte. Một cổng gác (`ChanGate`) cho phép mỗi lúc một kênh (USB hoặc BLE) giữ phiên tải ảnh. Trang web (thư mục `web/`, GitHub Pages) chuyển ảnh sang RV1 bằng JS theo đúng quy tắc `pc_app/retro/imgconv.py` + `rv.py`.

**Tech Stack:** Arduino-ESP32 4.0.0 (`#include <BLE.h>`, API mới: `BLE.begin`, `BLESecurity`, `BLECharacteristic::onWrite/notify`), LVGL 9.6, ArduinoJson 7; JS thuần (không build), Web Bluetooth, WebCodecs `ImageDecoder` cho GIF; test JS bằng Node 18 (`node --test`), test trang bằng Playwright trong `pc_app/.venv`.

**Spec:** `docs/superpowers/specs/2026-12-09-chang6-ble-dien-thoai-design.md` (gồm kết quả thử nhanh), cùng mục 6 của `docs/superpowers/specs/2026-12-03-retro-dock-design.md`.

## Global Constraints
- Tên quảng bá: `Retro`. UUID: dịch vụ `7e1a0001-5c3b-4e6a-9a59-2f1c0d0e0a01`, RX `7e1a0002-…` (Write | WriteNR, `BLEPermission::WriteAuthenticated`), TX `7e1a0003-…` (Notify, `BLEPermission::None`).
- Bảo mật: `setRandomPassKey()`, `regenPassKeyOnConnect(true)`, `BLEIOCapability::DisplayOnly`, `setAuthenticationMode(true, true, true)`. Mã hiện trên màn dock, không in ra Serial/log/status.
- Gói BLE ≤ 244 byte cả hai chiều. Trang ghi bằng `writeValueWithoutResponse`, xếp hàng từng lệnh; gặp "GATT operation already in progress" thì chờ 20 ms thử lại, tối đa 50 lần.
- BLE chỉ nhận các lệnh: `hello`, `img_list`, `img_begin`, `img_chunk`, `img_end`, `img_abort`, `img_del`, `img_order`. Lệnh khác trả `{"ok":false,"err":"not allowed"}`.
- Một phiên tải ảnh mỗi lúc: kênh khác đang giữ thì `img_begin/img_chunk/img_end/img_abort` trả `{"ok":false,"err":"busy"}`. Kênh giữ phiên mất kết nối (BLE ngắt, hoặc USB không gửi gì 30 s như cũ) thì phiên bị hủy, file tạm xóa.
- BLE tắt khi: rời trang "Ảnh từ điện thoại", 120 s không có lệnh và không kết nối, hoặc khi vào màn chờ. Không vào màn chờ khi đang có kết nối BLE.
- Bật BLE chỉ khi heap trống ≥ 46 KB + 40 KB + 8 KB và khối liền lớn nhất ≥ 32 KB; không đủ thì trang hiện "Không đủ bộ nhớ, thử lại sau".
- Kết nối thứ hai tới trong lúc đang có kết nối: ngắt kết nối cũ (mới nhất thắng); sau khi nối vẫn quảng bá lại để kết nối mới vào được.
- `img_chunk` qua BLE: `data` base64 ≤ 1024 byte như USB; stop-and-wait như USB.
- Trang web: chỉ tiếng Việt, phong cách Forest như `pc_app/retro/static` (màu `#1f2a1c`, `#EDE6D3`, `#8DB36B`). Ảnh vượt 1 MB sau khi gộp khung: báo đúng câu của app PC: "Ảnh động quá dài hoặc quá nhiều chi tiết để nén vừa 1 MB. Hãy cắt ngắn GIF."
- Firmware: `RETRO_FW` lên "0.7". Mọi chữ hiện lên dock qua `cleanText`.
- Test: `bash tests/host/run.sh` phải ra "TAT CA TEST DAT"; `cd pc_app && .venv/bin/python -m pytest -q` đạt; `node --test web/tests` đạt.

## Review Focus
1. Điện thoại ngắt giữa lúc gửi (tắt màn hình, ra khỏi tầm): dock hủy phiên, xóa file tạm, ảnh cũ còn nguyên; USB gửi được ngay sau đó.
2. USB đang gửi ảnh mà điện thoại cũng gửi: điện thoại nhận "busy" và trang báo "Dock đang nhận ảnh từ máy tính", không hỏng file nào.
3. Ghép sai mã / hết hạn mã: dock hiện lại "Đang chờ điện thoại", không treo; nối lại được.
4. Dòng JSON bị cắt giữa chừng (gói rơi, dòng > 2048 byte): dock trả `too long`/lỗi và vẫn nhận dòng sau.
5. GIF trên điện thoại cho ra RV1 khác bản PC: so byte với bản Python trên cùng điểm ảnh 160×128.

---

### Task 21: Lõi BLE thuần (ghép dòng, cắt gói, cổng gác kênh)

**Files:**
- Create: `firmware/retro/src/blelink.h`, `firmware/retro/src/blelink.cpp`
- Modify: `firmware/retro/src/proto.h`, `firmware/retro/src/proto.cpp` (lọc lệnh theo kênh)
- Test: `tests/host/test_blelink.cpp`, thêm dòng vào `tests/host/run.sh`

**Interfaces:**
- Produces:
  - `enum class Chan : uint8_t { Usb, Ble };`
  - `class ChanGate { bool allow(Chan c, const std::string& cmd, bool uploading); void began(Chan c); void ended(); Chan owner() const; bool held() const; }`: `allow` trả false khi lệnh tải ảnh đến từ kênh không giữ phiên trong lúc `uploading`.
  - `std::vector<std::string> splitPackets(const std::string& line, size_t maxLen = 244);` thêm `'\n'` vào cuối dòng rồi cắt.
  - `bool bleAllowed(const std::string& cmd);` danh sách lệnh BLE ở Global Constraints.
  - `std::string handleLine(const std::string& line, Model& m, ProtoHost& host, uint32_t now, Chan ch = Chan::Usb);` (giữ nguyên chữ ký cũ cho USB). Kênh BLE: lệnh ngoài danh sách → `not allowed`; cổng gác từ chối → `busy`.
  - `ProtoHost::gate()` trả `ChanGate&`.

- [ ] **Step 1: Viết test** `test_blelink.cpp`:
  - `splitPackets("a", 244)` → `{"a\n"}`; dòng 600 byte → 3 gói 244, 244, 113 (tổng 601); `maxLen` 0 hoặc dòng rỗng không treo.
  - `bleAllowed`: đúng 8 lệnh cho phép; `set`, `wifi_add`, `status`, `notify` bị chặn.
  - `ChanGate`: USB `img_begin` → `began(Usb)`; BLE `img_chunk` khi `uploading` → `allow` false; sau `ended()` BLE `img_begin` được phép; `img_list`, `img_del`, `img_order` luôn được (không phải lệnh phiên).
  - `handleLine` qua kênh BLE: `{"id":1,"cmd":"set","theme":1}` → `{"id":1,"ok":false,"err":"not allowed"}` và `m.cfg.theme` không đổi; khi USB giữ phiên, BLE `img_begin` → `err":"busy"`.
- [ ] **Step 2:** `bash tests/host/run.sh` → test mới FAIL (chưa có hàm).
- [ ] **Step 3: Cài đặt** theo Interfaces. `handleLine` gọi `host.gate().began(ch)` khi `img_begin` thành công và `ended()` khi `img_end`/`img_abort`/phiên bị hủy; ImgStore hủy phiên do hết giờ thì `app.cpp` gọi `ended()` (Task 22).
- [ ] **Step 4:** `bash tests/host/run.sh` → "TAT CA TEST DAT".
- [ ] **Step 5: Commit** `Chang 6 task 21: loi BLE (ghep dong, cat goi, cong gac kenh)`.

### Task 22: BLE trên dock và trang "Ảnh từ điện thoại"

**Files:**
- Create: `firmware/retro/src/ble.h`, `firmware/retro/src/ble.cpp` (phần cứng, không test máy)
- Modify: `firmware/retro/src/app.cpp`, `model.h/.cpp`, `ui.cpp`, `proto.h` (`RETRO_FW "0.7"`)
- Test: `tests/host/test_model.cpp`, `tests/host/render.cpp`

**Interfaces:**
- Consumes: Task 21 (`splitPackets`, `ChanGate`, `handleLine(..., Chan::Ble)`).
- Produces:
  - Model: `Settings` mục 2 mở trang con `sub = 2`; trường `Env::ble` gồm `enum class BleState { Off, NoMem, Waiting, Pairing, Connected, Receiving }`, `uint32_t passkey`, `int pct` (tiến độ nhận, -1 khi không nhận). Back thoát trang con → `UiAct::BleOff`; vào trang con → `UiAct::BleOn`.
  - `status` có thêm `"ble":{"state":"off|nomem|waiting|pairing|connected|receiving","owner":"usb|ble|none"}` (không bao giờ có mã ghép).
  - `ble.h`: `bool bleStart(); void bleStop(); void bleLoop(Model& m, uint32_t now);` `bleLoop` lấy byte từ hàng đợi (ring buffer 4 KB, ghi trong callback BLE, đọc trong loop), feed `LineReader` riêng, gọi `handleLine(..., Chan::Ble)`, notify từng gói của `splitPackets`.
- [ ] **Step 1: Test Model**: Cài đặt → Down Down (mục "Ảnh từ điện thoại") → OK: `sub == 2`, `act.kind == UiAct::BleOn`; Back: `sub == 0`, `act.kind == UiAct::BleOff`; màn chờ không bật khi `env.ble.state` là Connected/Receiving (tick 10 phút vẫn `!idle`); Up/Down trong trang con không làm gì.
- [ ] **Step 2: Test render** 5 ảnh `9-ble-*.png` cho 3 giao diện: "Đang chờ điện thoại" + hướng dẫn mở trang; "Mã ghép" với số 28 px `123456`; "Đã nối"; "Đang nhận 42%" + thanh tiến độ; "Không đủ bộ nhớ, thử lại sau". `expect` từng chữ, không tràn khung.
- [ ] **Step 3:** chạy test → FAIL.
- [ ] **Step 4: Cài đặt** Model/UI, rồi `ble.cpp` theo Global Constraints (UUID, bảo mật, heap guard, mới-nhất-thắng, quảng bá lại sau khi nối, tắt sau 120 s rảnh, `BLE.end(false)` khi tắt). Callback chỉ đẩy byte vào hàng đợi và cập nhật trạng thái bằng biến `volatile`; không gọi LVGL hay `handleLine` trong callback. BLE ngắt khi đang giữ phiên → `g_img.abort()` + `gate.ended()`.
- [ ] **Step 5:** `bash tests/host/run.sh` → đạt; `firmware/retro/build.sh` biên dịch không cảnh báo mới.
- [ ] **Step 6: Commit** `Chang 6 task 22: BLE tren dock, trang Anh tu dien thoai, fw 0.7`.

### Task 23: Chuyển ảnh sang RV1 bằng JS

**Files:**
- Create: `web/js/rv.js`, `web/js/conv.js`, `web/tests/rv.test.mjs`, `web/tests/conv.test.mjs`, `web/tests/fixtures/` (sinh bằng `web/tests/make_fixtures.py`)
- Test: `node --test web/tests`

**Interfaces:**
- Produces (ES module, chạy cả trình duyệt và Node):
  - `rv.js`: `export const W = 160, H = 128, MAX_FRAMES = 120, MAX_FILE = 1048576;` `export function toRgb565(rgba: Uint8ClampedArray): Uint16Array;` `export function encode(frames: Array<{px: Uint16Array, delay: number}>): Uint8Array;` cùng quy tắc op/byte với `pc_app/retro/rv.py`.
  - `conv.js`: `export function groupByTime(items: Array<{img, delay}>, k: number)` (cùng thuật toán `imgconv.group_by_time`); `export async function load(file: File): Promise<{w, h, frames: Array<{bitmap, delay}>}>` (GIF/WebP động qua `ImageDecoder`, ảnh tĩnh qua `createImageBitmap`; giới hạn 1000 khung, 120 MP tổng như PC); `export function render(src, crop, frameIdx): Uint8ClampedArray` (cắt + thu về 160×128 bằng canvas); `export async function convert(src, crop): Promise<Uint8Array>` (gộp ≤ 120 khung, delay 20..10000, ảnh 1 khung delay 0, vượt 1 MB thì chia đôi số khung tới khi vừa hoặc báo câu lỗi ở Global Constraints).
- [ ] **Step 1: Fixtures**: `make_fixtures.py` dùng `pc_app/retro/rv.py` để ghi vài bộ (điểm ảnh RGB565 ngẫu nhiên có hạt giống, 1 khung và 5 khung, vùng trùng giữa các khung) ra `fixtures/*.bin` + `*.rv`.
- [ ] **Step 2: Test**: `encode` cho ra byte trùng hệt `*.rv`; `toRgb565` của (255,0,0,255) = 0xF800, (0,255,0,255) = 0x07E0; `groupByTime` cùng đầu ra với Python trên các ca của `pc_app/tests/test_imgconv.py` (chép số vào test); file > 1 MB → báo đúng câu lỗi.
- [ ] **Step 3:** `node --test web/tests` → FAIL.
- [ ] **Step 4: Cài đặt** `rv.js`, `conv.js`.
- [ ] **Step 5:** `node --test web/tests` → đạt.
- [ ] **Step 6: Commit** `Chang 6 task 23: chuyen anh sang RV1 bang JS, so khop voi Python`.

### Task 24: Trang điện thoại

**Files:**
- Create: `web/index.html`, `web/app.css`, `web/js/ble.js`, `web/js/app.js`, `pc_app/tests/test_web_phone.py` (Playwright, giả `navigator.bluetooth`)
- Delete: `web/spike-ble.html`

**Interfaces:**
- Consumes: Task 23 (`conv.js`, `rv.js`), giao thức `img_*` của chặng 5 (mã lỗi trong `pc_app/retro/imgsend.py` `dock_msg`).
- Produces: `ble.js`: `export class DockBle { connect(); cmd(name, args, timeoutMs): Promise<object>; onclose; }` (ghép dòng trả lời từ notify, đối chiếu `id`, xếp hàng ghi, thử lại khi "in progress").
- [ ] **Step 1: Test Playwright** với trang chạy từ `web/` (server tĩnh tạm trong test) và `navigator.bluetooth` giả lập dock bằng JS (giữ `img_*` trong bộ nhớ như `pc_app/tests/fakedock.py`):
  - Nối → danh sách ảnh hiện; chọn PNG → xem trước hiện; gửi → thanh tiến độ tới 100%, ảnh mới ở cuối danh sách, dữ liệu dock giả trùng `convert`.
  - Dock giả trả `busy` cho `img_begin` → trang báo "Dock đang nhận ảnh từ máy tính".
  - Dock giả ngắt giữa lúc gửi → trang báo mất kết nối, nút Nối dock bật lại.
  - Giả lỗi "GATT operation already in progress" 3 lần liên tiếp → lệnh vẫn thành công.
  - Xóa, Lên/Xuống gửi đúng `img_del`, `img_order`.
  - Trình duyệt không có `navigator.bluetooth` → hiện "Cần Chrome trên Android".
- [ ] **Step 2:** chạy test → FAIL.
- [ ] **Step 3: Cài đặt** trang: các bước 1–4 của thiết kế, khung cắt kéo/phóng như app PC (`pc_app/retro/static/app.js` phần Màn chờ), cho cài ra màn hình chính (`manifest.webmanifest` tối thiểu).
- [ ] **Step 4:** `cd pc_app && .venv/bin/python -m pytest -q tests/test_web_phone.py` và `node --test web/tests` → đạt.
- [ ] **Step 5: Commit** `Chang 6 task 24: trang dien thoai gui anh qua Bluetooth`.

### Task 25: Thử thật với dock và điện thoại

**Files:**
- Modify: `tests/device/` (thêm `test_ble_gate.py`: USB giữ phiên thì trạng thái BLE trả busy, đọc qua lệnh `status` trường `ble`)
- Modify: `context.md`

- [ ] **Step 1:** Nạp fw 0.7; `pytest tests/device -v` đạt (gồm `test_img.py`).
- [ ] **Step 2: Đo RAM**: Wi-Fi nối, màn chờ đang phát GIF 120 khung, rồi vào trang BLE và gửi 1 MB từ điện thoại; `status.minHeap` ≥ 40 KB, không reset.
- [ ] **Step 3: Người dùng thử** (push lên GitHub Pages trước, hỏi trước khi push): ghép mã trên màn dock; gửi GIF 1 MB, ghi thời gian; tắt màn hình điện thoại giữa lúc gửi → ảnh cũ còn, gửi lại được; gửi qua USB trong lúc điện thoại đang gửi → một bên báo bận.
- [ ] **Step 4:** Cập nhật `context.md` (chặng 6, số đo), commit `Chang 6 task 25: thu that BLE + dien thoai`.
