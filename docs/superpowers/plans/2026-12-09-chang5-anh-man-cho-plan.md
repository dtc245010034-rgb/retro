# Chặng 5: Ảnh/GIF qua USB và màn chờ — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Người dùng kéo ảnh/GIF vào app máy tính, cắt khung, gửi qua USB; dock lưu vào flash và phát lần lượt ở màn chờ, kể cả khi máy tính tắt.

**Architecture:** Máy tính làm hết việc nặng: giải mã ảnh/GIF bằng Pillow, cắt, thu về 160×128, nén sang định dạng riêng `RV1` (RGB565, mỗi khung chỉ ghi điểm đổi so với khung trước). Dock chỉ giải nén từng khung thẳng vào một bộ đệm canvas 40 KB, đọc file theo khối 512 byte, nên không cần thư viện GIF hay bộ đệm thứ hai. File đi qua giao thức USB JSON sẵn có theo gói base64 1024 byte, có CRC32. Dock ghi file tạm rồi mới đổi tên, nên không bao giờ hỏng ảnh cũ.

**Tech Stack:** arduino-esp32 4.0.0, LVGL 9.6 (`lv_canvas`), LittleFS (phân vùng `storage` 0x7C0000 đã có trong `partitions.csv`), ArduinoJson 7; Python 3.12, aiohttp, Pillow.

**Spec:** `docs/superpowers/specs/2026-12-03-retro-dock-design.md` (§4 Màn chờ, Sóng và bộ nhớ; §5 màn Màn chờ, USB). Mockup đã duyệt: `mockup/app.html` mục "Màn chờ".

## Global Constraints

- Màn 160×128. RAM 512 KB, không PSRAM. Còn ít nhất **40 KB** heap (`minHeap`) khi tải nặng nhất (màn chờ đang phát + tải thời tiết HTTPS).
- Mỗi file ảnh trên dock tối đa **1 MiB (1048576 byte)**, 160×128, tối đa **120 khung**. Tối đa **32** ảnh.
- "File tải dở được xóa, không đè ảnh cũ."
- Màn chờ: phát lần lượt, giờ **ở góc, ở giữa hoặc ẩn**. Chưa có ảnh thì hiện đồng hồ lá rơi (đã có, `pageIdle`). Có thông báo thì thoát màn chờ (đã có), hết thời gian chờ thì quay lại.
- USB: JSON mỗi dòng, có `id`, trả `ok`/`error`; dòng tối đa `kMaxLine = 2048`. Mở cổng làm dock khởi động lại: đợi `hello`.
- Mọi chữ người dùng thấy là tiếng Việt có dấu (NFC). Tên ảnh qua `cleanText` trước khi hiện trên dock.
- Không thêm thư viện Arduino mới. Python chỉ thêm `Pillow`.
- Không nạp firmware dock lên ESP32-C6 Super Mini: kiểm VID `1a86` (dock) trước khi nạp; Super Mini là `303a`.
- Phiên bản firmware sau chặng này: `RETRO_FW "0.6"`.
- Commit không có dòng ghi tác giả AI.

## Định dạng `RV1` (dùng chung cho Task 16–19)

Số nguyên little-endian.

| Vị trí | Kiểu | Giá trị |
|---|---|---|
| 0 | 4 byte | `"RV1\0"` |
| 4 | u16 | rộng = 160 |
| 6 | u16 | cao = 128 |
| 8 | u16 | số khung, 1..120 |
| 10 | u16 | cờ = 0 (khác 0 là không hợp lệ) |

Sau đó mỗi khung: `u16 delay_ms` (20..10000; ảnh tĩnh ghi 0 và chỉ được phép khi số khung = 1), `u32 len`, rồi `len` byte lệnh. Lệnh duyệt điểm ảnh theo hàng, từ trái sang phải, trên xuống dưới:

- `0x00..0x3F`: bỏ qua `n+1` điểm (giữ nguyên như khung trước; khung đầu coi khung trước là đen `0x0000`).
- `0x40..0x7F`: lặp `n+1` lần một điểm `u16` RGB565 theo sau (n = byte & 0x3F).
- `0x80..0xFF`: `n+1` điểm `u16` liền nhau theo sau (n = byte & 0x7F).

Một khung hợp lệ khi lệnh phủ **đúng** 20480 điểm và dùng **đúng** `len` byte. File hợp lệ khi tổng kích thước khớp đến byte cuối, không thừa. RGB565 theo thứ tự byte của bộ đệm `lv_canvas` kiểu `LV_COLOR_FORMAT_RGB565` (u16 little-endian, R ở 5 bit cao).

## Giao thức USB thêm mới

| Lệnh | Trường | Trả lời `ok` | Lỗi (`error`) |
|---|---|---|---|
| `img_begin` | `name` (≤ 40 ký tự), `size`, `crc` (CRC32 IEEE của cả file) | `{}` | `too big`, `full` (quá 32 ảnh), `no space`, `bad name` |
| `img_chunk` | `off`, `data` (base64, ≤ 1024 byte thật) | `{"have": n}` | `offset` (kèm `have`), `no upload`, `too big` |
| `img_end` | – | `{"file": k}` | `crc`, `format`, `size`, `no upload` |
| `img_abort` | – | `{}` | – |
| `img_list` | – | `{"items":[{"file","name","size","frames"}], "total", "used"}` theo thứ tự phát | – |
| `img_del` | `file` | `{}` | `no file` |
| `img_order` | `files` (đủ và đúng các `file` đang có) | `{}` | `order` |

`set` nhận thêm khóa `idleClock`: 0 = ở góc, 1 = ở giữa, 2 = ẩn (giá trị khác → 0). `status.cfg` có `idleClock`.

Bỏ dở: `img_begin` mới, `img_abort`, khởi động lại, hoặc 30 s không có `img_chunk` đều xóa file tạm.

## Review Focus

1. **Rút USB hoặc tắt app giữa lúc gửi:** ảnh cũ còn nguyên, file tạm bị xóa (lúc khởi động, lần `img_begin` sau, hoặc sau 30 s). Test ở Task 17 (máy) và Task 20 (thật).
2. **Bộ nhớ đầy:** `img_begin` từ chối khi `size` > chỗ trống thật (trừ 16 KB dự phòng). Không bao giờ để lại nửa file. Test ở Task 17.
3. **File `.rv` hỏng trên flash** (mất điện, bit lỗi): màn chờ bỏ qua file đó, không treo, không khởi động lại. Test bộ giải mã với dữ liệu cắt cụt/sai ở Task 16, màn chờ ở Task 18.
4. **Màn chờ đang phát cùng lúc tải thời tiết HTTPS:** `minHeap` ≥ 40 KB, không reset. Test thật ở Task 18 bước 5.
5. **File nguồn lạ:** PNG 8000×8000 (bom giải nén), GIF trong suốt, GIF 1 khung, GIF 300 khung, tên file có dấu hoặc emoji. Test ở Task 19.

---

### Task 16: Định dạng RV1: bộ nén Python và bộ giải nén C++

**Files:**
- Create: `pc_app/retro/rv.py`, `firmware/retro/src/rv.h`, `firmware/retro/src/rv.cpp`
- Test: `pc_app/tests/test_rv.py`, `tests/host/test_rv.cpp`, dữ liệu mẫu `tests/host/data/rv/*.rv` (sinh bằng `rv.py`, commit vào git)
- Modify: `tests/host/run.sh` (thêm test_rv), `pc_app/requirements.txt` (`Pillow`)

**Interfaces:**
- Produces (Python): `encode(frames: list[tuple[bytes, int]]) -> bytes` (mỗi phần tử: 40960 byte RGB565 và `delay_ms`); `decode(data: bytes) -> list[tuple[bytes, int]]` (để test); `to_rgb565(img: PIL.Image) -> bytes` (ảnh RGB 160×128, làm tròn gần nhất, không dither).
- Produces (C++): `class RvReader { bool open(RvSrc& src); uint16_t frames() const; bool next(uint16_t* px, uint16_t& delayMs); }`, trong đó `struct RvSrc { virtual size_t read(uint8_t* b, size_t n) = 0; virtual bool rewind() = 0; virtual size_t size() = 0; }`. `next` giải khung kế vào `px` (20480 điểm, giữ điểm bị bỏ qua), trả false nếu dữ liệu sai; hết khung thì tự quay về khung đầu (khung đầu luôn vẽ lên nền đen). `bool rvValidate(RvSrc&, uint16_t& frames)` duyệt hết file, không cần bộ đệm điểm ảnh.
- Bộ giải nén đọc file qua bộ đệm 512 byte, không cấp phát động.

- [ ] **Step 1: Test Python** `test_rv.py`:
  - `decode(encode(x)) == x` cho: 1 khung tĩnh (delay 0); 3 khung có khung giống hệt khung trước; khung ngẫu nhiên (toàn literal); khung một màu (toàn run).
  - Khung giống hệt khung trước nén còn ≤ 2 × ceil(20480/64) byte.
  - `encode` từ chối: 0 khung, 121 khung, delay 0 khi > 1 khung, delay < 20 hoặc > 10000.
  - `to_rgb565` của điểm (255,0,0) cho `0xF800`, (0,255,0) cho `0x07E0`, (0,0,255) cho `0x001F`, little-endian.
  - Ghi 5 file mẫu vào `tests/host/data/rv/` (`still.rv`, `anim3.rv`, `noise.rv`, `solid.rv`, cùng `*.expect` là RGB565 thô của từng khung nối liền).
- [ ] **Step 2: Test C++** `test_rv.cpp` (nguồn đọc từ bộ nhớ):
  - Giải 5 file mẫu, so từng khung với `.expect`.
  - Dữ liệu sai đều trả false và không ghi ra ngoài 20480 điểm (đặt vùng canh 64 điểm sau bộ đệm, kiểm còn nguyên): cắt cụt ở mọi vị trí của `anim3.rv`; magic sai; rộng 161; số khung 0 và 121; cờ ≠ 0; `len` lớn hơn phần còn lại; lệnh phủ 20481 điểm; lệnh phủ 20479 điểm; thừa 1 byte cuối file.
  - `rvValidate` đồng ý với `open`+`next` trên mọi ca trên.
- [ ] **Step 3:** Chạy cả hai, thấy FAIL. Viết `rv.py`, `rv.h/.cpp`. Chạy `bash tests/host/run.sh` (phải in `TAT CA TEST DAT`) và `cd pc_app && .venv/bin/python -m pytest -q tests/test_rv.py`: PASS.
- [ ] **Step 4:** Commit.

### Task 17: Kho ảnh trên dock và lệnh USB

**Files:**
- Create: `firmware/retro/src/imgstore.h`, `imgstore.cpp`
- Modify: `proto.cpp/.h` (lệnh `img_*`, khóa `idleClock`), `settings.cpp/.h`, `model.h` (`cfg.idleClock`), `app.cpp` (gắn LittleFS, gọi `tick` của kho), `retro.ino` nếu cần
- Test: `tests/host/test_imgstore.cpp`, thêm ca vào `tests/host/test_proto.cpp`, `tests/device/test_img.py`

**Interfaces:**
- `ImgStore` làm việc qua lớp `ImgFs` trừu tượng (`open/read/write/rename/remove/exists/list/total/used`); bản thật bọc LittleFS (`/img/`), bản host dùng bộ nhớ RAM, có thể giả lập đầy và lỗi ghi.
- `ImgStore`: `bool begin(ImgFs&)` (dọn file tạm, bỏ mục mất file, xóa file lạ); `Err start(name,size,crc,now)`; `Err chunk(off,data,len,now,uint32_t& have)`; `Err finish(int& file)`; `void abort()`; `void tick(now)` (bỏ dở 30 s); `const std::vector<ImgItem>& items()`; `Err del(file)`; `Err order(const std::vector<int>&)`; `bool openReader(int file, RvSrc*&)`.
- Danh mục lưu ở `/img/index.json` (`[{file,name,size,frames}]` theo thứ tự phát), ghi qua file tạm rồi đổi tên. Ảnh ở `/img/<file>.rv`, `file` là số tăng dần, không dùng lại trong một lần chạy. File tạm: `/img/.tmp`.
- CRC32 IEEE tính dần trong `chunk`. `finish` kiểm kích thước, CRC, rồi `rvValidate`; sai thì xóa file tạm.
- Chỗ trống = `total − used − 16384`.

- [ ] **Step 1: Test host** `test_imgstore.cpp`: gửi trọn một file mẫu thì có trong `items()` đúng tên, kích thước, số khung; CRC sai → `crc`, file tạm bị xóa, `items()` không đổi; `off` sai → `offset` với `have` đúng; `begin` khi đang có file tạm thì dọn; `tick` sau 30 001 ms bỏ dở; đầy chỗ → `no space` và không tạo file; lỗi ghi giữa chừng → không thêm mục, ảnh cũ còn; ảnh thứ 33 → `full`; `order` thiếu hoặc lặp → `order`; khởi động lại (đối tượng mới, cùng FS) giữ thứ tự và tên; `index.json` hỏng → dựng lại từ các file `.rv` hợp lệ (tên rỗng); tên 41 ký tự hoặc có ký tự điều khiển → `bad name`.
- [ ] **Step 2: Test proto** trong `test_proto.cpp`: dòng `img_chunk` với 1024 byte base64 lọt vừa `kMaxLine`; base64 hỏng → `error`; `set idleClock 7` → 0.
- [ ] **Step 3:** Viết code, chạy `bash tests/host/run.sh`: PASS. Biên dịch `firmware/retro/build.sh`: không cảnh báo mới.
- [ ] **Step 4: Nạp và test trên board** (kiểm VID `1a86` trước; nhớ không mở cổng khi người dùng đang dùng `dock.py`). `tests/device/test_img.py`:
  - Gửi ảnh 1 MiB (sinh bằng `rv.py` từ khung nhiễu): xong trong ≤ 40 s, `img_list` có ảnh, `used` tăng.
  - Bỏ dở ở 50 %, mở lại cổng (dock khởi động lại): `img_list` như trước khi gửi.
  - CRC sai → `crc`, danh sách không đổi.
  - `img_order`, `img_del`, rồi khởi động lại: thứ tự còn đúng.
  - Gửi cho đến khi `no space` hoặc `full`, rồi xóa hết: `used` về gần ban đầu.
- [ ] **Step 5:** Commit.

### Task 18: Phát ảnh ở màn chờ

**Files:**
- Create: `firmware/retro/src/idleplay.h`, `idleplay.cpp`
- Modify: `ui.cpp` (màn chờ có ảnh), `app.cpp`, `model.h`, `tests/host/render.cpp` (ảnh chụp)
- Test: `tests/host/test_idleplay.cpp`, `tests/device/test_img.py` (thêm ca)

**Interfaces:**
- `IdlePlayer`: `void enter(ImgStore&, now)` (cấp bộ đệm 40960 byte; không cấp được hoặc chưa có ảnh thì `active()` = false và UI dùng đồng hồ lá rơi như cũ); `void leave()` (trả bộ đệm, đóng file); `bool tick(now)` (true khi khung mới đã vào bộ đệm); `const uint16_t* pixels()`; `bool active()`.
- Thời lượng mỗi ảnh: ảnh tĩnh 10 s; ảnh động chạy hết vòng đang dở sau khi đủ 10 s, tối đa 30 s. Hết thì sang ảnh kế theo thứ tự `items()`, hết danh sách thì quay về đầu.
- File không mở được hoặc `next` trả false: bỏ qua trong lần chờ này; mọi ảnh đều hỏng thì về đồng hồ lá rơi.
- Giờ trên ảnh: `idleClock` 0 = góc dưới phải, chữ 14 px trên nền tối mờ; 1 = giữa, 28 px như `pageIdle`; 2 = ẩn.
- Bộ đệm hiện bằng `lv_canvas` (`LV_COLOR_FORMAT_RGB565`), chỉ gọi `lv_obj_invalidate` khi có khung mới.

- [ ] **Step 1: Test host** `test_idleplay.cpp` (đồng hồ giả, kho trong RAM): ảnh tĩnh đổi sau đúng 10 s; ảnh động 3 khung × 100 ms đổi ở vòng đầu tiên kết thúc sau ≥ 10 s; ảnh động dài 25 s thì đổi sau 25 s, dài 50 s thì cắt ở 30 s; file hỏng bị bỏ qua; mọi file hỏng thì `active()` = false; `leave()` trả bộ đệm (đếm cấp phát).
- [ ] **Step 2: Ảnh chụp** trong `render.cpp`: màn chờ với `anim3.rv` ở 3 kiểu giờ, và với tên ảnh 40 ký tự có dấu (không hiện tên trên dock; chụp để kiểm không vỡ bố cục). Thêm vào bộ ảnh `tests/host/out/`.
- [ ] **Step 3:** Viết code, chạy host test: PASS. Nâng `RETRO_FW` lên `"0.6"`, biên dịch, nạp (kiểm VID).
- [ ] **Step 4: Test board** (thêm vào `test_img.py`): đặt `idleSec` 30, gửi 2 ảnh, chờ 31 s: `status.idle` = true, `status.idleImg` (thêm vào `status`: `file` đang phát hoặc −1) khác −1; gửi `notify` thì `idle` = false; 31 s sau lại phát.
- [ ] **Step 5: Đo nặng nhất:** màn chờ phát ảnh động 120 khung, đồng thời ép tải thời tiết (lệnh `set lat/lon` khác giá trị cũ để dock tải lại) 5 lần: `minHeap` ≥ 40 KB, `up` không về 0.
- [ ] **Step 6:** Commit.

### Task 19: Màn "Màn chờ" trên app máy tính

**Files:**
- Create: `pc_app/retro/imgconv.py`, `pc_app/retro/imgsend.py`
- Modify: `pc_app/retro/web.py`, `pc_app/retro/link.py` (nếu cần hàm gửi lệnh chờ trả lời), `pc_app/retro/static/index.html`, `app.js`, `app.css`
- Test: `pc_app/tests/test_imgconv.py`, `pc_app/tests/test_imgsend.py`, thêm ca Playwright, `tests/fakedock.py` (giả lập lệnh `img_*`)

**Interfaces:**
- `imgconv.load(data: bytes) -> Src` (Pillow, `Image.MAX_IMAGE_PIXELS = 40_000_000`, quá thì lỗi "Ảnh quá lớn"); `Src.size`, `Src.frames`; `imgconv.convert(src, crop: (x, y, w, h)) -> bytes` (RV1). Khung trong suốt ghép lên nền đen. Quá 120 khung thì bỏ bớt đều khung, cộng dồn delay. Sau khi nén còn > 1 MiB thì bỏ một nửa số khung (gộp delay) cho tới khi vừa; 1 khung mà vẫn quá thì lỗi.
- `imgsend.send(link, data, name, progress_cb) -> int`: `img_begin`, các `img_chunk` 1024 byte, `img_end`. Lỗi `offset` thì gửi lại từ `have`. Mất kết nối thì gọi `img_abort` nếu còn cổng và báo lỗi "Mất kết nối dock, ảnh cũ vẫn còn".
- Route (đều qua `guard` như các route khác):
  - `POST /api/idle/src` (multipart, ≤ 20 MB) → `{id, w, h, frames}`, giữ trong RAM, tối đa 3 ảnh nguồn.
  - `POST /api/idle/preview {id, crop}` → PNG 160×128 khung đầu, đã qua RGB565.
  - `POST /api/idle/send {id, crop, name}` → bắt đầu gửi; tiến độ qua ws `{"type":"img_progress","pct":n}`, xong `{"type":"img_done","file":k}` hoặc `{"type":"img_error","msg":...}`.
  - `GET /api/idle/list`, `POST /api/idle/order {files}`, `DELETE /api/idle/{file}`.
  - `idleClock` đặt qua `POST /api/dock/set` sẵn có.
- Giao diện theo mockup: ô kéo thả, khung cắt (kéo để dời, thanh "phóng to"), xem trước 160×128 phóng ×2 không làm mờ, danh sách thứ tự (▲/▼, Xóa), "Giờ trên ảnh: Ở góc / Ở giữa / Ẩn", thanh bộ nhớ (`used/total` thật), nút "Gửi lên dock" có tiến độ. Chỉ một lần gửi cùng lúc.

- [ ] **Step 1: Test** `test_imgconv.py`: PNG 300×200 cắt (0, 0, 250, 200) → đúng 160×128; GIF 3 khung giữ delay; GIF 300 khung → ≤ 120 khung, tổng thời gian giữ ±1 %; GIF trong suốt → điểm trong suốt thành đen; PNG 8000×8000 → lỗi "Ảnh quá lớn"; ảnh nhiễu 120 khung → kết quả ≤ 1 MiB; dữ liệu không phải ảnh → lỗi "Không đọc được ảnh".
- [ ] **Step 2: Test** `test_imgsend.py` với `fakedock`: gửi trọn, có tiến độ tăng dần đến 100; dock trả `offset` một lần thì gửi lại đúng chỗ; dock mất giữa chừng → lỗi đúng chữ, không treo; `no space` → lỗi "Dock hết chỗ chứa ảnh".
- [ ] **Step 3: Playwright:** thả file PNG, thấy xem trước; gửi, thấy tiến độ và ảnh mới trong danh sách; ▲ đổi thứ tự; Xóa có hỏi lại; tên file có dấu hiện đúng; chụp `tests/out/5-man-cho.png`, `verify_ui.py` đạt (tương phản, bo góc).
- [ ] **Step 4:** Viết code, chạy `cd pc_app && .venv/bin/python -m pytest -q`: PASS. Commit.

### Task 20: Thử thật và người dùng xác nhận

- [ ] **Step 1 (agent, dock cắm, VID `1a86`):** chạy app, gửi một GIF thật ~1 MB: thời gian gửi ≤ 40 s; rút USB ở giữa rồi cắm lại: ảnh cũ còn, app báo lỗi đúng chữ, gửi lại được.
- [ ] **Step 2: Người dùng xác nhận:** ảnh đẹp, đúng màu trên dock; GIF chạy mượt; 3 kiểu giờ; tắt máy tính (dock còn điện) thì màn chờ vẫn phát; thông báo đến thì thoát màn chờ.
- [ ] **Step 3:** Cập nhật `context.md`, sổ tiến độ, commit.
