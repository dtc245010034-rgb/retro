# Retro (ESP32-C6): bối cảnh dự án

Cập nhật: 2026-12-05 (cuối phiên cloud). Repo: https://github.com/dtc245010034-rgb/retro

## Mục tiêu sản phẩm
**Retro** là thiết bị để bàn hình TV cổ mini, chạy bằng ESP32-C6. Máy cắm USB liên tục, không có pin, không cần hàn: linh kiện nối bằng dây dupont và đặt vào hộp in 3D.
- **Wi-Fi:** nhận thông báo từ các máy trong mạng, kêu báo.
- **BLE:** kết nối điện thoại hoặc PC để đẩy nội dung lên màn và đổi giao diện.
- **App PC** (web, Web Serial qua USB): điều khiển máy, gửi thông báo, nạp ảnh/GIF cho màn hình chờ.
- **Màn hình chờ:** phát ảnh/GIF do người dùng nạp, có hiện giờ.

## Cấu trúc thư mục
| Đường dẫn | Nội dung |
|---|---|
| `firmware/retro/retro.ino` | Firmware C6 chính, fw 0.4: chỉ gọi `appSetup`/`appLoop` trong `src/app.cpp`. Biên dịch, nạp: `firmware/retro/build.sh` |
| `firmware/retro/src/` | `text` lọc chữ Việt, `model` trạng thái, `ui`/`theme`/`fonts` LVGL, `keys` 3 nút, `proto` giao thức USB, `settings` NVS, `board` phần cứng, `app` ghép |
| `firmware/retro/src/net.cpp`, `wifimgr.cpp` | Wi-Fi (fw chặng 3): tối đa 5 mạng, mật khẩu lưu **không mã hóa** trong NVS namespace `wifi` vì flash encryption đang tắt; không bao giờ in ra log, `status` hay sự kiện |
| `firmware/retro/tools/dock.py` | Gửi lệnh cho dock bằng tay: `status`, `set brightness=40`, `notify app người_gửi nội_dung`, `beep` |
| `mockup/` | Mockup dock và app PC đã duyệt, `verify.py` kiểm tra |
| `tests/host/` | Test chạy trên máy: `bash tests/host/run.sh` (cần LVGL 9.6.0 và ArduinoJson 7 trong `~/Arduino/libraries`) |
| `tests/device/` | Test trên board (pytest + pyserial): `pytest -v -s tests/device` |
| `docs/superpowers/` | Thiết kế, kế hoạch, sổ tiến độ |
| `pc_app/index.html` | App PC (bản demo chạy được) |
| `ui_demo/ui_demo.html` | Demo giao diện màn 160×128 kèm hộp và 3 nút |
| `WIRING.md` | Sơ đồ nối dây, nguồn 3.3 V, tụ ổn áp |
| `case/` | Vỏ OpenSCAD (chỉ giữ v5, bản cũ xóa, xem git history), STL in trong `print_v5/` |

## Phần cứng (đã chốt)
| Linh kiện | Ghi chú |
|---|---|
| ESP32-C6 N16, MUSE LAB, 2 cổng USB-C (CH343 + native) | Đo được 54×27 mm. Anten lồi khỏi mép PCB khoảng 7 mm |
| TFT 1.8" ST7735 128×160, PCB đỏ V1.1, có khe SD | Khoảng 58×35 mm. J1 để hở, chạy tốt ở 3.3 V. Không dùng SD |
| DHT11 module | 32×14 mm |
| 3 nút 12×12×7.3 | Chân dẹt, cắm dupont dễ lỏng. Dùng 2 chân chéo nhau |
| Buzzer **thụ động** dạng module | Phát bằng `tone()` ở 2.7 kHz |
| Breadboard mini 170 lỗ + tụ hóa 470 µF 10 V | Làm điểm chia 3V3/GND. Tụ ổn áp khi Wi-Fi phát xung |

### Nguồn: **chỉ dùng 3.3 V**
- USB 5 V đi vào LDO trên board C6, ra 3V3, rồi cấp cho tất cả module. Chân 5V để trống.
- Dòng đỉnh khoảng 550 mA, tất cả đi qua LDO. **Cần đọc mã IC LDO** trên board để biết nó chịu được bao nhiêu.
- Biện pháp bảo vệ bắt buộc: chân 5V để trống. Nên có: tụ 470 µF, phân màu dây (đỏ 3V3, đen GND). Không dùng cầu chì PTC vì làm sụt áp đường 3.3 V.

### Sơ đồ chân C6 (khớp với `retro.ino`)
- SPI: SCK 21, MOSI 19, MISO 20. TFT: CS 18, DC 6, RST 7. Đèn nền 22 (PWM, nối thẳng). SD không dùng.
- Nút: 2, 3, 11 (trên / OK / dưới, vì nút xếp dọc trên vỏ), kéo xuống GND, dùng INPUT_PULLUP.
- Buzzer: 4. DHT: 10. 
- Còn trống: 0, 1, 23. GPIO 14 không được đưa ra chân trên C6 dùng flash ngoài (N16).
- Tránh: GPIO 12/13 (USB), 16/17 (UART0), 8/9/15 (strapping), 24–30 (flash).

## Firmware
Biên dịch bằng arduino-cli với **arduino-esp32 4.0.0**. fw 0.4 (Task 6) biên dịch sạch: app 627 KB, RAM tĩnh 30,8 KB. **Đã nạp lên board** (2026-12-08): test board 10/10, minHeap ~389 KB, uiUs ~18 ms, drawUs ~50 ms; người dùng đã kiểm chữ, theme, nút, độ sáng. Task 6 đã soát độc lập và sửa.
- **Giao thức USB** (UART0 qua CH343, **921600 baud**, JSON mỗi dòng): gửi `{"id":7,"cmd":"..."}`, nhận `{"id":7,"ok":true,...}` hoặc `{"id":7,"ok":false,"err":"..."}`. Khởi động xong dock tự gửi `{"evt":"hello","device":"retro","fw":"0.4"}`.
  - `hello`; `status` (temp/tempRaw/hum là `null` khi DHT lỗi 3 lần liền, page, notes, unread, cfg, heap, minHeap, maxBlock, up, uiUs, drawUs; uiUs/drawUs là lớn nhất từ lần `status` trước).
  - `notify{app,sender,body,beep?,at?}`: cần `body`; `at` là phút trong ngày, thiếu thì lấy giờ dock, chưa có giờ thì không hiện giờ.
  - `set{brightness,theme,clock,idleSec,sound,tempOffset}`: cả lệnh hợp lệ mới đổi; sai kiểu hoặc khóa lạ thì `bad value`/`unknown key`, không đổi gì; giá trị ngoài phạm vi thì đưa về mặc định (độ sáng thì kẹp 5..255). Lưu NVS sau 2 s không đổi.
  - `beep{ms}`: 1..2000 ms. Lỗi khác: `bad json`, `no cmd`, `unknown cmd`, `no body`, `line too long` (dòng > 2048 byte bị bỏ tới hết dòng).
- **Nút:** chống dội 30 ms; ▲/▼ khi nhấn; OK khi nhả; giữ OK 630 ms (30 + 600) là Back. Âm bấm 12 ms khi bật âm báo.
- **Cài đặt** lưu NVS namespace `retro`, mỗi mục một khóa; khởi động thì xóa namespace `spike` cũ.
- Màn: ST7735 `INITR_BLACKTAB`, `setRotation(3)`, LVGL vẽ từng phần 2 × 20 dòng, đảo byte RGB565 trước khi đẩy.
- Chưa có trong fw 0.4: đổi cài đặt bằng nút trên dock (trang Cài đặt mới chỉ là danh sách), giờ, Wi-Fi, thời tiết, ảnh/GIF.

## Giao diện màn hình (thiết kế trong `ui_demo`)
- **Phong cách:** giống vỏ hộp, màu kem/rêu/lá, nền xanh rêu tối kiểu CRT, dây leo nhỏ ở mép trái, icon lá trên thanh tiêu đề.
- **3 bộ màu:** Rêu đêm (mặc định), Kem sáng, Hoàng hôn. Đổi qua BLE, qua app, hoặc bấm OK ở trang Bluetooth.
- **4 trang:** Trang chủ (nhiệt độ, độ ẩm, Wi-Fi, thông báo), Thông báo, Bluetooth, Thông tin. Điều hướng bằng ▲ / OK / ▼.
- **Màn hình chờ:**
  - Sau một khoảng thời gian không bấm nút thì vào chế độ chờ (app chỉnh được 30 s / 1 / 5 phút / tắt).
  - Chưa nạp gì thì hiện đồng hồ lá rơi. Đã nạp thì phát lần lượt ảnh và GIF.
  - Cách hiện giờ: **ở góc** (mặc định), **ở giữa** (có viền chữ), hoặc **ẩn**. Đặt chung cho mọi mục hoặc riêng từng ảnh/GIF.
- **Chữ dài** tự cắt thành "…". Cỡ chữ tối thiểu 8 px, vì vùng hiển thị thật chỉ khoảng 37×29 mm.
- **Khi chuyển vào firmware:** không vẽ được emoji (phải tự vẽ icon), cần font có dấu tiếng Việt hoặc dùng LVGL, bỏ hiệu ứng sọc ngang CRT.

## App PC (`pc_app/index.html`)
- Chạy bằng Chrome/Edge (cần Web Serial). Có nút "Chạy thử không cần máy" để giả lập.
- **Các phần:** Tổng quan, Gửi thông báo, Giao diện (bộ màu, độ sáng, cách hiện giờ, thời gian chờ), Ảnh & GIF, Nhật ký.
- **Ảnh & GIF:**
  - Kéo thả GIF/PNG/JPG/WebP. App thu về 160×128, chọn Vừa khung hoặc Lấp đầy. Ảnh tĩnh chọn được thời gian hiện 5/8/15/30 s.
  - Có thanh dung lượng tính trên 8 MB flash. Có bộ giải mã GIF tự viết, không phụ thuộc `ImageDecoder`.
- **Giao thức (JSON mỗi dòng):**
  - Đã có trong firmware: `notify`, `page`, `beep`, `status`.
  - **Firmware chưa có:** `theme`, `bright`, `idle`, `idle_clock`, `gif_begin` / `gif_data` / `gif_end` / `gif_del` / `gif_opt`, `img_begin` / `img_data` / `img_end`.
  - Dung lượng hiện chỉ là ước tính. Khi làm thật, app cần nén lại GIF ở 160×128 (ví dụ bằng gifenc) và gửi base64 thật.

## Vỏ in 3D (`case/`)
- **Bản hiện tại `dock_v5.scad`:**
  - Kiểu TV retro mini, khoảng 92×76×58 mm, mặt trước nghiêng 22°.
  - Màn bên trái, 3 nút xếp dọc bên phải. Dây leo, lá, rêu ở góc trước-trái và góc sau-phải (đối xứng).
  - Màu (4 màu in cùng lúc, bám theo ui_demo/pc_app: kem + rêu + lá + nâu ấm; dùng PLA + PETG đều được): thân PLA Lite White, rêu PLA Silk Light Green, lá PETG Green, dây leo PETG Dark Brown; đáy PETG Dark Brown in riêng.
- **Tấm đáy:** 4 vít M3. ESP32 lật úp có móc gài, USB-C ra mặt sau, khe tản nhiệt.
- **File in `print_v5/`:**
  - Đa màu (AMS 4 slot): body + vine + leaf + moss.
  - Hoa văn: dây leo + lá + rêu ở góc trước-trái và lặp lại đối xứng ở góc sau-phải (`vine_w`, `leaf_w`, `moss_w`, `vine_wc`, `leaf_wc` trong `dock_v5.scad`).
  - Đã sửa va chạm linh kiện (trụ DHT, trụ đỡ ESP32 sau, trụ vít gần nút), kiểm tra bằng giao thể tích.
  - Một màu: body_mono. Thêm tấm đáy: base.
  - In PETG, layer 0.16.
- **Gói gửi nhà in `case/gui_in/` (+ `gui_in.zip`):** chỉ file in, không có linh kiện giả.
  - `Retro_dock_v5_4mau.3mf` (5 chi tiết đã gán màu) + 5 STL + `GHI_CHU_IN.txt` (ghi chú tiếng Việt cho nhà in) + 2 ảnh vỏ.
  - Khi đổi thiết kế: xuất lại STL trong `print_v5/`, chép sang `gui_in/` (đổi tên Than_body, Reu_moss, La_leaf, DayLeo_vine, TamDay_base), dựng lại 3MF (gộp 4 chi tiết màu + đáy đặt riêng, mỗi chi tiết một `basematerials`), tạo lại zip.
  - 3MF chưa mở thử trong slicer. Màu kho nhựa của người dùng: PETG (Gray, Red, Dark Brown, Green, Yellow, Navy Blue, Orange, Black, Misty Blue), PLA Lite (White, Yellow, Gray, Black), PLA Silk (Light Green, Sky Blue, Light Purple...). Không có màu kem, không có xanh rêu nhạt.
- **Kiểm tra va chạm (làm 2026-12-02):** ghép thân + đáy + linh kiện giả rồi giao thể tích bằng OpenSCAD. Đã sửa 3 lỗi: trụ DHT bên phải đè góc bo và thân cảm biến, 2 trụ đỡ PCB phía sau ESP32 nằm trên cổng USB-C, trụ vít dưới-phải vướng module nút. Hiện không còn va chạm (chỉ vít chui vào lỗ ren, có chủ ý). Chưa thử với linh kiện thật.
- **Đã thử và bỏ:** cành cây dài chạy dọc hông phải rồi bò qua nóc. Người dùng bảo lùi lại. Có trong git history (commit 71b1412).
- **Tên file:** các file `.scad`/`.stl` vẫn tên `dock_v*` để không lệch đường dẫn. Dòng đầu file đã đổi tên thành Retro.
- **Công tắc trong scad:** `fast`, `ex`, `show_parts`, `part` (view/body/base/inside/moss/leaf/body_mono), `deco`, `leaf_icon`, `tilt`, `r`.
- **Lệnh OpenSCAD:**
  - Render PNG: `openscad -o out.png --imgsize=1100,800 --colorscheme=Tomorrow --camera=46,35,20,70,0,-38,280 dock_v5.scad`
  - Xuất STL: `openscad -D 'part="body"' -o x.stl dock_v5.scad`

## Việc còn mở
1. **Test phần cứng:** nạp fw 0.4 và chạy `tests/device` (Task 6 bước 5, xem "Làm tiếp từ đây").
2. ~~Đưa giao diện mới vào `retro.ino`~~: xong ở fw 0.4 (5 trang LVGL, 3 bộ màu, font Việt), chờ thử trên board.
3. **Firmware lưu và phát ảnh/GIF:**
   - Lưu vào LittleFS, dùng thư viện AnimatedGIF và TJpg_Decoder.
   - Ghép giờ vào từng dòng ảnh để màn không nháy.
   - Thêm các lệnh `gif_*` / `img_*` / `theme` / `idle*` / `bright`.
4. **BLE trên C6:** quảng bá tên "Retro", nhận nội dung và lệnh đổi giao diện từ điện thoại.
5. **Wi-Fi:** nhận thông báo từ các máy trong mạng.
6. **App PC:** nén GIF thật, gửi base64 thật, đọc phản hồi `ok` / tiến độ từ máy.
7. **Vỏ hộp:**
   - Thêm chỗ cho breadboard mini 35×47 mm. Khoảng trống hiện còn khoảng 19 mm giữa ESP32 và buzzer, không đủ. **Đang chờ người dùng chọn:** nới vỏ thêm ~20 mm, hoặc dời buzzer và xếp lại.
   - Ý tưởng thêm đã tìm tài liệu (chưa làm): vách chắn nhiệt giữa ESP32 và DHT11 + khe thoát khí (DHT11 dễ đo lệch ~5°C vì nóng lây; cân nhắc BME280), anten cách PCB màn khoảng 7 mm (nên chừa 5–8 mm, thử Wi-Fi/BLE trên bản in thật), hốc dán chân cao su, lỗ treo tường (keyhole), chỗ kẹp dây USB, ống dẫn sáng LED. PETG nở khi nóng nên chừa thêm 0.05–0.1 mm; lỗ vít tự ren ~85% đường kính danh nghĩa.
   - Đo bằng thước kẹp: `usb_z`, `tft_glass_t`, `tft_win_off`, `dht_s_x`.
   - Kiểm tra móc gài ở đầu USB và khe hở giữa PCB màn với vấu giữ ESP32.
   - In thử bằng PLA trước khi in PETG.
8. **Kiểm tra trên board:** mã IC LDO của board C6, transistor của module buzzer (S8550 thì lúc nghỉ phải để mức HIGH).

## Làm tiếp từ đây (cập nhật 2026-12-05)
Nhánh `retro-dock`, đã push và đưa vào `main` ngày 2026-12-05 (hai nhánh trùng nhau; làm tiếp trên `retro-dock`, xong đợt thì đưa vào `main`). Cách chạy: subagent Sonnet 5.5 làm từng task, một agent khác soát, Claude kiểm tra; commit sau mỗi việc; xem hạn 5 giờ và tuần trước mỗi task (không giao khi 5 giờ ≥ 80% hoặc tuần ≥ 85%). Sổ chi tiết trên máy này, không vào git: `.superpowers/sdd/2026-12-03-retro-dock-plan/progress.md`.

| Task | Trạng thái |
|---|---|
| 1. Thử sức chứa radio | **Xong**, đạt ngưỡng (số đo ở mục dưới) |
| 2. Mockup `mockup/dock.html`, `mockup/app.html` | **Xong**, người dùng duyệt cả hai (app làm lại hướng Forest, có đổi ảnh nền, thêm app thông báo) |
| 3. `cleanText` / 4. `Model` | **Xong**, đã soát |
| 5. Giao diện LVGL | **Xong**, đã soát, người dùng ưng ảnh dựng trên máy; chưa nạp board |
| 6. Ghép board, cài đặt, fw 0.4 | Bước 1–4 **xong** (code, test host, biên dịch). Còn bước 5–7 cần board: nạp, test trên board, người dùng xác nhận |
| Chặng 3–9 | Mới có lộ trình, chưa có kế hoạch chi tiết. Chặng 7 mới thêm: thiết bị ESP-NOW (người dùng đồng ý 2026-12-05), Zigbee lùi xuống 8, Windows 9 |

**Bước tiếp theo (cập nhật 2026-12-05, cuối phiên cloud):**
1. **Task 6 bước 5–7, làm trên máy Linux có board** (code đã xong, đã biên dịch và test trên máy):
   ```bash
   git pull && git switch retro-dock-3ebgap      # nhánh của phiên cloud; gộp vào retro-dock sau khi thử xong
   bash tests/host/run.sh                         # phải ra "TAT CA TEST DAT (all)"
   firmware/retro/build.sh                        # biên dịch; arduino-cli mặc định ở /home/dog/esp32/tools/arduino-cli
   UPLOAD=/dev/ttyACM0 firmware/retro/build.sh    # nạp (board đang chạy spike_radio; sao lưu ở ~/retro-backup/)
   pip install pytest pyserial
   pytest -v -s tests/device                      # in heap, uiUs, drawUs; cần minHeap >= 40 KB
   ```
   - Rút dây DATA của DHT11 rồi chạy `RETRO_DHT_UNPLUGGED=1 pytest -v tests/device -k dht` (temp phải là `null`).
   - Đo thêm: `uiUs` (dựng cây) và `drawUs` (vẽ) khi bấm qua 5 trang; thấy giật thì báo.
   - Người dùng xác nhận (bước 6): chữ, màu 3 bộ (`dock.py set theme=1`), 3 nút, giữ OK để quay lại, độ sáng (`dock.py set brightness=20`), màn chờ (`dock.py set idleSec=30`).
   - Task 6 xong (2026-12-08). Còn: test rút dây DHT (`RETRO_DHT_UNPLUGGED=1`). App PC phải đọc cổng USB theo khối (readline từng byte làm CH343 rớt byte); mở cổng làm dock reset nên chờ `hello`.
   - Nếu màn lệch màu hoặc lệch mép: thử `INITR_GREENTAB` trong `src/board.cpp`. Nếu 921600 không ổn: đổi `kBaud` trong `src/app.cpp` và đặt `RETRO_BAUD`.
- **Chặng 7 (xong, 2026-12-18):** kế hoạch `docs/superpowers/plans/2026-12-18-chang7-espnow-plan.md`, task 26–28 xong và soát (fw dock 0.8: `devices.*`, `espnmsg.*`, `espnow.cpp`; công tắc `firmware/node_espnow/`, nạp bằng `UPLOAD=/dev/ttyACMx bash firmware/node_espnow/build.sh`, script tự chặn nếu VID khác 303a). Giao thức v1: PAIR_REQ/PAIR_HOLD/PAIR_OK (X25519 → LMK), SET/STATE, PONG mã hóa làm bằng chứng còn nghe nhau. Thử thật: ghép qua giao diện dock ~3 s (kênh router 11), bật/tắt + đổi màu đúng, rút điện công tắc → "Không phản hồi" trong 35 s (người dùng xác nhận), minHeap 151 KB (Wi-Fi). **Bài học phần cứng:** IDF bỏ mọi gói KHÔNG mã hóa từ MAC đang là peer mã hóa (công tắc phải xóa peer cũ trước khi ghép lại); ack tầng MAC không chứng minh bên kia giải mã được. Sửa thêm sau thử thật: dock đọc sổ thiết bị sai kiểu NVS (mất ghép sau khởi động, 7d8118b); khi có công tắc, nối lại router chỉ dò kênh ESP-NOW, 5 lần mới quét đủ kênh (hết cảnh công tắc mất liên lạc ~160 s khi router tắt); công tắc lưu MAC dock + LMK một khóa có CRC (9ecca11). Gói giả: 28 STATE không mã hóa từ đúng MAC bị dock bỏ, vẫn báo "Không phản hồi". minHeap 156 KB (Wi-Fi + ESP-NOW + màn chờ). Soát toàn chặng (Opus): 0 Critical. Người dùng xác nhận bằng mắt: điều khiển được khi bật Bluetooth (log bị ngắt giữa chừng, chưa có số). **Còn tồn:** chưa thử router đổi kênh thật; đổi màu khi đèn tắt sẽ bật đèn; dock chưa báo lỗi khi tạo khóa ghép thất bại.
- **Chặng 8 (Zigbee, người dùng chọn 2026-12-18: chuyển BLE sang core 3.3 để chạy được Zigbee):** core 4.0 ghép hỏng (cả ví dụ chính thức); core 3.3.13 (cài riêng `~/.arduino-core33`, `--config-file ~/.arduino-core33/cli.yaml`) chạy: vào mạng 2,9 s, lệnh 100–150 ms, LED sáng đúng. Bẫy: end device nhớ mạng cũ, phải factory reset trước khi ghép mạng mới. **Xung đột:** BLE của Retro cần core 4.0, Zigbee chỉ chạy 3.3 → chọn: chờ/báo lỗi core 4.x, hoặc chuyển BLE sang API 3.3. Bản thử: `firmware/spike_espnow_*`, `firmware/spike_zigbee_*`. Gỡ crash: `esptool read-flash 0xFF0000 0x10000`, giải bằng `esp-coredump` + gdb riscv. Bước đầu (2026-12-18): biên dịch firmware Retro bằng core 3.3 (`--config-file ~/.arduino-core33/cli.yaml --libraries ~/Arduino/libraries`, cờ `-DLV_CONF_INCLUDE_SIMPLE -I firmware/retro/src`) dừng ngay ở `ble.cpp` (không có `BLE.h` kiểu mới); các file khác chưa biết. Bảng phân vùng Retro chưa có `zb_storage`/`zb_fct`: cần chừa từ app1, giữ nguyên vùng ảnh 0x810000 và NVS 0xFD0000.
- **Việc lẻ còn sót:** thử lại lỗi reset với cục sạc (đã sửa DHT, chạy 30 phút OK khi cắm PC); trả lời USB mất vài ký tự khi màn chờ phát ảnh; mục "Màn hình" trong Cài đặt dock chưa làm; thử ghi BLE từ máy chưa ghép (nRF Connect); xác nhận app tự chạy sau khi khởi động lại máy; hai bài thử Wi-Fi chặng 3 (sai mật khẩu, tắt router 10 phút); dọn thư mục `firmware/spike_radio/` (chưa theo dõi) và các sổ `.superpowers/sdd/` cũ.
- **Chặng 6 (xong, 2026-12-12):** kế hoạch `docs/superpowers/plans/2026-12-09-chang6-ble-dien-thoai-plan.md`, task 21–24 + lượt sửa sau soát cuối (0c87f83: kết nối lạ không đá điện thoại đã ghép, khoảng kết nối 7,5–15 ms, 4 khối liền, kiểm mã hóa khi ghi). fw 0.7 đã nạp; test thiết bị 19/20 (bài USB 1 MB 40,1 s, vượt ngưỡng 40 s như cũ khi kho đã có ảnh). Người dùng thử điện thoại: ghép mã trên màn dock, gửi GIF lớn, tắt màn hình giữa lúc gửi đều ổn. Trang: https://dtc245010034-rgb.github.io/retro/. Chưa thử: ghi từ máy chưa ghép (nRF Connect). **Lỗi reset ở màn chờ: đã sửa (2026-12-18, f030c23).** Coredump trong flash (vùng `coredump` 0xFF0000) chỉ ra watchdog ngắt (mcause 0x18) khi thư viện DHT tắt ngắt quá lâu; thay bằng trình đọc DHT11 tự viết (`dht11.cpp`, tắt ngắt tối đa 6 ms). Chạy 30,5 phút ở màn chờ không reset (nguồn từ PC; chưa thử lại với cục sạc). Còn thấy: trả lời USB mất vài ký tự khi màn chờ đang phát ảnh.
- **Chặng 5 (xong, 2026-12-09):** kế hoạch `docs/superpowers/plans/2026-12-09-chang5-anh-man-cho-plan.md`, fw 0.6. Ảnh/GIF qua USB (định dạng RV1, lệnh `img_*`, kho LittleFS `/img`, tối đa 32 ảnh), màn chờ phát ảnh, app có màn "Màn chờ" (cắt khung, xem trước, thứ tự, bật/tắt màn chờ, giờ 6 vị trí `idleClock` 0..5, màu chữ giờ dock tự chọn theo độ sáng ảnh). Thử thật: test thiết bị `tests/device/test_img.py` 5/5; gửi 1 MB 30,9 s khi kho trống, ~41 s khi đã có ảnh 0,5 MB (firmware cũ cũng vậy, không phải lỗi mới; test đặt ngưỡng 40 s nên có thể báo trượt); minHeap 150 KB khi phát 120 khung + tải thời tiết. Bài học: đọc/ghi flash (phát ảnh, lưu NVS) trong lúc nhận ảnh làm rơi byte UART, nên đều hoãn khi `g_img.uploading()`. Cũng sửa theo góp ý: OK ở Trang chủ/Thời tiết không kẹt nút, lên/xuống vòng lặp, sóng Wi-Fi lên thanh trên (3 vạch), ô phải Trang chủ chỉ độ ẩm. Còn trong Cài đặt dock: mục Màn hình, Thiết bị chưa làm. Lỗi nhỏ để sau: `.superpowers/sdd/2026-12-09-chang5-anh-man-cho-plan/final-review.md`.
- **Chặng 4 (xong, đã push 2026-12-09):** kế hoạch `docs/superpowers/plans/2026-12-08-chang4-app-linux-plan.md`. Task 12–15 xong, đã soát: lõi `pc_app/retro` (USB + web 127.0.0.1), bắt thông báo D-Bus và lọc app, giao diện Forest (4 màn), tự khởi động (`~/.config/autostart/retro.desktop`), khóa chạy một bản (`~/.config/retro/lock`, `running` giữ cổng + mã đăng nhập 0600), `pc_app/install.sh`. Thử thật với dock: thông báo 0,07 s, app tắt bị chặn, 50 thông báo không treo (dock giữ 20), cắm lại USB nối lại ~2,5 s. Người dùng đã xác nhận app thật, đổi thời tiết, đổi Wi-Fi, đổi ảnh nền. Còn: xác nhận tự chạy sau khi khởi động lại máy, soát toàn chặng. Lỗi nhỏ để sau: xem `task-14-review.md`, `task-15-review.md` trong sổ `.superpowers/sdd/2026-12-08-chang4-app-linux-plan/progress.md`. Test: `cd pc_app && .venv/bin/python -m pytest -q`.
- **Chặng 3 (2026-12-08):** fw 0.5 đã nạp. Task 7–10 xong và soát sạch; Task 11: nối Dog ~25 s, giờ NTP lệch ≤ 2 s, thời tiết Hà Nội lấy được, minHeap ~199 KB sau HTTPS, stack task tải còn 6,8/12 KB, test board 16/16, chạy 30 phút không reset, RAM không tụt; người dùng đã kiểm màn hình. **Để sau (người dùng hẹn):** thử sai mật khẩu bằng điểm phát điện thoại (thêm mạng bằng `dock.py wifi add`, cố ý gõ sai, chọn Nối trên dock, phải hiện "Sai mật khẩu", rồi quên mạng đó); tắt router 10 phút xem giữ số cũ + "Cập nhật…" và tự nối lại. Mạng "402" không thấy khi quét (mã 201): có thể tắt hoặc chỉ 5 GHz; dock đang lưu "402" và "Dog".
2. **Xong (fw 0.4.1, 78948ee):** sửa 3 lỗi nhỏ từ review Task 6 (DHT không đọc khi USB bận liên tục; `set` ngoài khoảng bị đổi ngầm, nên trả lỗi; lưu NVS lỗi không thử lại). Báo cáo review không vào git; tóm tắt ở đây.
   Board thử chặng 7–8: ESP32-C6 Super Mini, thông số ở `docs/hardware/c6-super-mini.md`.
3. Viết kế hoạch chi tiết chặng 3 (Wi-Fi, giờ, thời tiết), kèm tìm hiểu vì sao Wi-Fi nối chậm và mạng thứ nhất thất bại. Chuỗi thời tiết, tên thiết bị phải qua `cleanText` trước khi vào `Env`.
3. Khi làm app thật: đổi tiêu đề "App đã từng gửi thông báo" thành "App được gửi lên dock"; mọi chuỗi từ app khác phải qua `esc()` hoặc `textContent`.
4. Việc nhỏ còn để lại: thay "..." bằng "…" trong UI.

**Dựng trình biên dịch ở máy không có Arduino IDE** (cách đã làm trong phiên cloud, máy chủ `downloads.arduino.cc` bị chặn): tải arduino-cli 1.3.1 từ GitHub releases; clone `espressif/arduino-esp32` tag `4.0.0` vào `~/Arduino/hardware/espressif/esp32`; tải `esp32-arduino-libs`, `riscv32-esp-elf-gcc`, `esptool` theo `package/package_esp32_index.template.json` vào `tools/`; clone thư viện vào `~/Arduino/libraries`; chạy `FQBN_PKG=espressif CTAGS_DIR=<thư mục có ctags> firmware/retro/build.sh` (ctags của Arduino; `exuberant-ctags` làm hỏng bước tạo prototype, dùng ctags rỗng cũng được vì `retro.ino` không cần prototype).

**Nhớ khi viết firmware thật:** màn lắp ngược nên dùng `tft.setRotation(3)` (đã đổi trong `retro.ino` và `spike_radio.ino` ngày 2026-12-05); bật Zigbee trước, rồi Wi-Fi, rồi BLE; gọi `esp_coex_wifi_i154_enable()`; xóa NVS namespace `spike`.

### Sang máy khác (Windows)
Bộ nhớ của Claude và thư mục `.superpowers/` không đi theo git, nên phiên mới đọc: file này, spec, kế hoạch, và `docs/superpowers/progress/2026-12-03-retro-dock-progress.md` (bản sao sổ tiến độ).
- Lấy code: `git clone https://github.com/dtc245010034-rgb/retro.git` rồi `git switch retro-dock`.
- Nạp board cần: driver CH343, Python 3 + `pyserial`, arduino-cli với core `esp32:esp32` 4.0.0, thư viện `lvgl` 9.6.0, Adafruit ST7735/GFX và các thư viện trong phần `#include`. Cổng là `COMx`, không phải `/dev/ttyACM0`. `build.sh` cần Git Bash và sửa đường dẫn arduino-cli. Chưa thử trên Windows.
- Việc không cần board: sửa mockup, Task 3, Task 4 (test chạy trên máy, cần trình biên dịch C++).
- App thông báo Windows (chặng 8) cần đúng máy Windows để thử.
- Sao lưu board `~/retro-backup/` chỉ có trên máy Linux, không đưa lên git.
- Cách làm việc người dùng chốt: trả lời tiếng Việt; subagent Sonnet 5.5 làm, Claude soát; commit sau mỗi việc; xem hạn 5 giờ và tuần trước mỗi task; push thì hỏi trước; không thêm dòng ghi công; không chạm mật khẩu Wi-Fi; ghét "AI slop".
- Hai máy: `git pull` trước khi làm, push khi xong, đừng sửa song song.

## Hướng hiện tại (2026-12-03)
- Bản thiết kế: `docs/superpowers/specs/2026-12-03-retro-dock-design.md`, **đã duyệt**. Kế hoạch: `docs/superpowers/plans/2026-12-03-retro-dock-plan.md`, **đã duyệt**. Bản này thay các mục cũ khi có mâu thuẫn.
- ESP-NOW vào phạm vi (2026-12-05): board ESP32 bất kỳ làm công tắc/cảm biến, chung danh sách Thiết bị với Zigbee, xem spec mục 7.
- Zigbee quay lại phạm vi: C6 tự làm coordinator, không cần H2. Code Zigbee cũ đã gỡ, còn trong git (commit a266deb).
- Board đã đấu dây và đã chạy tốt `retro` fw 0.3; hiện đang nạp `spike_radio` (bản thử). DHT11 đọc tốt; người dùng xác nhận màn, 3 nút, buzzer ổn.
- LED màn nối thẳng GPIO 22 (người dùng bỏ điện trở vì sáng hơn). Chỉnh sáng đã xác nhận bằng mắt. Chưa đo dòng; nếu chân hỏng hoặc màn chập chờn thì nghĩ tới đây trước, thêm transistor.

## Thử sức chứa Wi-Fi + BLE + Zigbee + LVGL + HTTPS (Task 1, 2026-12-03)
Code ở `firmware/spike_radio/` (sketch, `lv_conf.h`, `partitions.csv`, `build.sh`, `measure.py`, `wifi_setup.py`). Bảng phân vùng (đã sửa, xem dưới) chép vào `firmware/retro/partitions.csv` (chưa dùng cho `retro.ino`). Board đang chạy `spike_radio`, **không phải** `retro`: bản đầu tiên trên board (desk-dock 0.1) ở `~/retro-backup/desk-dock-0.1-20261203.bin`, fw 0.3 thì biên dịch lại từ `firmware/retro`, vùng ffat cũ đã sao lưu ở `~/retro-backup/ffat-20261203.bin` (đúng 0x9F0000 byte).

**Đã đo (thật, trên board, bản không log):**
- App 2.348.607 byte, 56% của phân vùng 4 MiB (đạt "dưới 4 MB"). RAM tĩnh 67.648 byte.
- Chạy 10 phút với LVGL 29 fps (2 bộ đệm 160×16), BLE quảng bá "Retro" (host thấy tên), Zigbee coordinator đã lập mạng kênh 25, Wi-Fi STA quét liên tục (56 lần quét, 5–9 mạng thấy, 0 lỗi): heap trống 141.604–142.728, `min` 132.856, khối liền nhỏ nhất 116.724, 0 lần khởi động lại, 0 panic, Serial không im quá 12 s. Ngăn xếp tối thiểu còn: LVGL 4.572, loop 6.092, https 11.984 byte.
- Heap theo giai đoạn (trống): lúc đầu 320.860; sau LVGL 302.244; sau Zigbee 245.840; sau Wi-Fi 193.044; sau BLE (NimBLE) và task HTTPS 132.884.
- NVS cũ 20 KB: 201/630 ô đã dùng sau khi Zigbee lập mạng 0 thiết bị (số này là của bảng phân vùng cũ, xem mục sửa bên dưới).

**Phát hiện (core 4.0.0), ảnh hưởng thiết kế:**
- Zigbee lập mạng **treo 30 s rồi lỗi** nếu BLE hoặc Wi-Fi đã khởi động trước. Chỉ chạy được khi Zigbee khởi động trước, rồi mới Wi-Fi và BLE (đã đo: Zigbee+BLE, Zigbee+Wi-Fi, cả ba).
- Core không gọi `esp_coex_wifi_i154_enable()`. Thiếu lệnh này, khi Zigbee đã chạy thì Wi-Fi quét thấy 0 mạng. Gọi lệnh này thì quét thấy lại 7–9 mạng, nhưng mỗi lần quét chậm khoảng gấp đôi (~10 s so với ~5 s).
- Dữ liệu Zigbee nằm trong phân vùng `nvs`, **không** dùng `zb_storage`/`zb_fct` (core 4.0.0). **Đã sửa bảng phân vùng:** bỏ `nvs` 20 KB ở 0x9000, `zb_storage`, `zb_fct`; thêm `nvs,data,nvs,0xFD0000,0x20000` (128 KB). Khoảng trống 0x9000 để không dùng. Cả hai file `partitions.csv` đã cập nhật; số đo sau khi đổi ở mục "Sửa lần 1" trong báo cáo Task 1.

**CHƯA đo:** điện thoại kết nối BLE, ghép thiết bị Zigbee (chưa có board thứ hai), chạy lâu hơn 30 phút, giao diện thật 5 trang.

**Sửa lần 1 (bảng phân vùng mới, đo lại 2 phút):** `nvs` 128 KB ở 0xFD0000 (không còn `zb_storage`/`zb_fct`, khoảng 0x9000 bỏ trống). Zigbee lập mạng bình thường (zb=1), NVS tổng 4032 ô, đã dùng 84 sau khi lập mạng 0 thiết bị. Trạng thái Zigbee (cùng PAN) và Preferences còn nguyên sau khởi động lại. Heap tối thiểu mới 130.764, khối liền nhỏ nhất 114.676, 0 reset. `measure.py` nay thêm tiêu chí zb==1, ble==1 và không có `evt:error`. HTTPS và 30 phút vẫn **chưa đo**.

**Đo 30 phút với Wi-Fi thật (2026-12-03): ĐẠT.** LVGL 29 fps + BLE quảng bá + Zigbee coordinator + Wi-Fi, HTTPS Open-Meteo mỗi 30 s: 59/59 thành công (có kiểm tra chứng chỉ), trung vị 2,9 s, lâu nhất 5,9 s; `min` heap 76.884 (ngưỡng 40.960), khối liền nhỏ nhất 63.476, 0 reset, Wi-Fi không rớt sau khi nối. Không thấy heap giảm dần.

**Còn nghi vấn Wi-Fi:** lần nhập đầu ở mạng WPA1/WPA2 báo thất bại (mã 0, rồi 36 = tự board ngắt) và ở mạng WPA2 thứ hai có 23 lần ngắt trước khi nối được; sau khởi động lại thì nối trong 10 s. Chưa biết do mật khẩu, do mạng hay do chia sóng với Zigbee. Chặng 3 phải ghi mã lý do thật, không báo lỗi sớm ở 25 s, và thử lại mạng WPA1/WPA2. Trước khi nạp firmware thật phải xóa namespace `spike` trong NVS (có mật khẩu dạng thường).
