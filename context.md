# Retro (ESP32-C6): bối cảnh dự án

Cập nhật: 2026-12-05. Repo: https://github.com/dtc245010034-rgb/retro

## Mục tiêu sản phẩm
**Retro** là thiết bị để bàn hình TV cổ mini, chạy bằng ESP32-C6. Máy cắm USB liên tục, không có pin, không cần hàn: linh kiện nối bằng dây dupont và đặt vào hộp in 3D.
- **Wi-Fi:** nhận thông báo từ các máy trong mạng, kêu báo.
- **BLE:** kết nối điện thoại hoặc PC để đẩy nội dung lên màn và đổi giao diện.
- **App PC** (web, Web Serial qua USB): điều khiển máy, gửi thông báo, nạp ảnh/GIF cho màn hình chờ.
- **Màn hình chờ:** phát ảnh/GIF do người dùng nạp, có hiện giờ.

## Cấu trúc thư mục
| Đường dẫn | Nội dung |
|---|---|
| `firmware/retro/retro.ino` | Firmware C6 chính (bản 0.3; giao diện mới ở `src/`, chưa ghép) |
| `firmware/retro/src/` | Lọc chữ Việt, trạng thái, giao diện LVGL, font |
| `firmware/spike_radio/` | Bản thử sức chứa radio (đang nạp trên board) |
| `mockup/` | Mockup dock và app PC đã duyệt, `verify.py` kiểm tra |
| `tests/host/` | Test chạy trên máy: `bash tests/host/run.sh` |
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
Biên dịch thử bằng arduino-cli với **arduino-esp32 4.0.0**: `retro.ino` biên dịch được. **Chưa chạy thử trên phần cứng.**
- **`retro.ino` (C6, fw 0.2):**
  - Giao diện vẽ bằng Adafruit_ST7735, gồm 3 trang Home / Thông báo / Info.
  - Nhận lệnh JSON qua USB: `notify`, `page`, `brightness`, `beep`, `status`.
  - Đã sửa `beep()` sang `tone(PIN_BUZZER, 2700, ms)` cho buzzer thụ động.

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
1. **Test phần cứng:** nạp `retro.ino`, test từng module (nguồn, màn, nút, DHT11, buzzer).
2. **Đưa giao diện mới vào `retro.ino`:** 4 trang, 3 bộ màu, font tiếng Việt (cân nhắc LVGL với buffer vẽ từng phần).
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
Nhánh `retro-dock`, đã push và đưa vào `main` ngày 2026-12-05 (hai nhánh trùng nhau; làm tiếp trên `retro-dock`, xong đợt thì đưa vào `main`). Cách chạy: subagent Sonnet 5.5 làm từng task, một agent khác soát, Claude kiểm tra; commit sau mỗi việc; xem hạn 5 giờ và tuần trước mỗi task (không giao khi 5 giờ ≥ 75% hoặc tuần ≥ 85%). Sổ chi tiết trên máy này, không vào git: `.superpowers/sdd/2026-12-03-retro-dock-plan/progress.md`.

| Task | Trạng thái |
|---|---|
| 1. Thử sức chứa radio | **Xong**, đạt ngưỡng (số đo ở mục dưới) |
| 2. Mockup `mockup/dock.html`, `mockup/app.html` | **Xong**, người dùng duyệt cả hai (app làm lại hướng Forest, có đổi ảnh nền, thêm app thông báo) |
| 3. `cleanText` / 4. `Model` | **Xong**, đã soát |
| 5. Giao diện LVGL | **Xong**, đã soát, người dùng ưng ảnh dựng trên máy; chưa nạp board |
| 6. Ghép board, cài đặt, fw 0.4 | Chưa làm |
| Chặng 3–9 | Mới có lộ trình, chưa có kế hoạch chi tiết. Chặng 7 mới thêm: thiết bị ESP-NOW (người dùng đồng ý 2026-12-05), Zigbee lùi xuống 8, Windows 9 |

**Bước tiếp theo (cập nhật 2026-12-05):**
1. Task 6: ghép board, cài đặt, `retro.ino` fw 0.4, nạp và thử trên dock. Lưu ý từ Task 5: `uiSync(Model&)` không const; `Model` có thêm `detail`, `scroll`, `scrollMax`, `Env`; `Notification.at` là phút trong ngày; `m.temp` là số DHT thô (UI tự cộng `tempOffset`); hàm đẩy hình phải đảo byte RGB565; UI dựng lại cả cây khi đổi nên phải đo heap và thời gian trên board. Từ lượt soát Task 5: chuỗi thời tiết và tên thiết bị phải qua `cleanText` trước khi vào `Env`; nên băm trạng thái theo từng trang để nhiệt độ nhảy không dựng lại trang khác (lá rơi ở màn chờ bị giật); xóa macro thừa `LV_USE_CUSTOM_FONT_DEFAULT`; cân nhắc thay "..." bằng "…".
2. Viết kế hoạch chi tiết chặng 3 (Wi-Fi, giờ, thời tiết), kèm tìm hiểu vì sao Wi-Fi nối chậm và mạng thứ nhất thất bại.
3. Khi làm app thật: đổi tiêu đề "App đã từng gửi thông báo" thành "App được gửi lên dock"; mọi chuỗi từ app khác phải qua `esc()` hoặc `textContent`.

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
