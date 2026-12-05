# Retro dock: bản thiết kế

Ngày: 2026-12-03. Trạng thái: **chờ duyệt**. Dấu ◆ là lựa chọn của Claude, sửa được.

## 1. Mục đích
Dock để bàn hình TV cổ, cắm USB vào máy tính. Nhìn một cái là biết giờ, thời tiết, thông báo. Bật tắt và xem được thiết bị ESP-NOW và Zigbee tự làm. Đổi ảnh/GIF màn chờ từ điện thoại hoặc app máy tính. Dễ dùng, đẹp, đủ tính năng, đúng chất retro.

**Làm:** thời tiết theo khu vực tự chọn; thông báo từ app tự chọn; thiết bị ESP-NOW (ESP32 bất kỳ) và Zigbee; đổi ảnh/GIF qua BLE (Chrome Android) và USB; app cho Linux và Windows; chỉnh sáng thật.

**Không làm:** phát nhạc, điều khiển qua internet, app iPhone, đèn màu hay cảm biến Zigbee. Đi dây và vỏ do người dùng lo.

**Coi là thất bại nếu:** chữ Việt lỗi dấu, các phần đè lên nhau, dock tự khởi động lại, app trông như mẫu AI làm sẵn.

## 2. Ràng buộc
- ESP32-C6 N16: flash 16 MB, RAM 512 KB, không PSRAM. **Wi-Fi chỉ 2.4 GHz.**
- Wi-Fi, ESP-NOW, BLE, Zigbee chung một bộ thu phát. ESP-NOW chạy trên radio Wi-Fi nên phải cùng kênh với router. Zigbee chấp nhận thỉnh thoảng trễ, nên lệnh phải có xác nhận và gửi lại.
- Màn 160×128, vùng sáng khoảng 37×29 mm, 3 nút.
- Chân giữ như `WIRING.md`, chỉ đổi: **LED màn từ 3V3 sang GPIO 22 (PWM)**. Ảnh mặt sau (PCB V1.1) cho thấy LED chỉ qua điện trở R4 vài ohm, không có transistor. Người dùng đã thử và chọn nối thẳng GPIO 22, chỉnh sáng được; dòng chưa đo. Nạp firmware mới **trước**, dời dây **sau**. Khi dời phải rút USB.

- J1 đang hở và màn chạy tốt ở 3.3 V: **giữ nguyên, không nối J1**. Hàng chân SD chưa hàn nên không dùng thẻ SD, GPIO 5 và 20 rảnh.

## 3. Các cách làm đã cân nhắc
| Phần | Cách chọn ◆ | Cách khác, lý do không chọn |
|---|---|---|
| Giao diện dock | **LVGL 9**: tự xếp bố cục, tự cắt chữ, nhúng font Việt | Adafruit GFX đang dùng: nhẹ hơn nhưng phải tự canh từng điểm ảnh, dễ đè nhau, chữ Việt khó đẹp. Nếu LVGL thiếu RAM thì quay về cách này, vẽ qua bộ đệm 40 KB |
| App máy tính | **Python chạy nền + giao diện web cục bộ**, mở thành cửa sổ riêng, có icon khay | Electron: nặng. Tauri: nhẹ nhưng thêm Rust, khó sửa. Trang web thuần: không đọc được thông báo |
| Điện thoại | **Web Bluetooth trên Chrome Android**, đặt ở GitHub Pages (người dùng chọn) | Trang qua Wi-Fi: dùng được cả iPhone, để sau |

## 4. Dock

### Điều khiển
▲/▼ đổi trang hoặc di chuyển trong danh sách. OK vào hoặc chọn. **Giữ OK để quay lại.** Khi đang ở màn chờ, lần bấm đầu chỉ đánh thức.

### 5 trang
```
┌──────────────────────┐  ┌──────────────────────┐
│ Retro      ᯤ   09:41 │  │ Thời tiết      09:41 │
│ ┌────────┐ ┌───────┐ │  │  ☁  29°  Mây rải rác │
│ │ 27,1°C │ │ 70%   │ │  │  Mưa 40%   Gió 8km/h │
│ └────────┘ └───────┘ │  │ ┌─────┬─────┬─────┐  │
│ ☁ 29° Thái Nguyên    │  │ │ T6  │ T7  │ CN  │  │
│ 2 thông báo mới      │  │ │24-31│23-30│24-32│  │
│        ▪ · · · ·     │  │ └─────┴─────┴─────┘  │
└──────────────────────┘  └──────────────────────┘
```
(Tên khu vực chỉ là ví dụ.)

1. **Trang chủ:** nhiệt độ, độ ẩm trong phòng, thời tiết rút gọn, số thông báo chưa đọc.
2. **Thời tiết:** hiện tại và 3 ngày tới. Mất mạng thì giữ số cũ kèm giờ cập nhật.
3. **Thông báo:** tên app, người gửi, nội dung đầy đủ (cuộn được). Giữ 20 cái gần nhất trong RAM, mất điện là hết. Có thông báo thì kêu và tự hiện.
4. **Thiết bị:** một danh sách chung cho thiết bị ESP-NOW và Zigbee, OK để bật/tắt (thiết bị chỉ đọc như cảm biến thì hiện số đo). Mất liên lạc thì hiện "Không phản hồi", không giả vờ đã bật.
5. **Cài đặt:**
   - Màn hình: độ sáng, bộ màu, thời gian vào chờ, kiểu giờ, âm báo.
   - Wi-Fi: trạng thái, tên mạng, sóng, IP, bật/tắt, chọn mạng đã lưu, quên mạng. **Mật khẩu nhập từ app máy tính** vì gõ bằng 3 nút rất khổ.
   - Đổi ảnh qua điện thoại: bật BLE 3 phút và hiện mã 6 số.
   - Zigbee: mở ghép thiết bị 3 phút.
   - ESP-NOW: mở ghép thiết bị 60 giây.
   - Thiết bị: firmware, RAM, bộ nhớ, thời gian chạy, bù nhiệt độ, khôi phục gốc (hỏi lại).

### Hình thức
- 3 bộ màu trong `ui_demo`: Rêu đêm, Kem sáng, Hoàng hôn. Giữ dây leo ở mép trái. Icon tự vẽ, không dùng emoji.
- Font có đủ dấu Việt (NFC), khử răng cưa ◆ Be Vietnam Pro, cỡ 11 và 14, số lớn 28. Đây là font giấy phép mở. Ký tự lạ và emoji bị bỏ, không hiện ô vuông.
- Mọi ô có kích thước cố định, chữ dài tự cắt "…" hoặc cuộn. Kiểm tra bằng ảnh chụp từng trang với chuỗi dài nhất và 134 chữ có dấu.

### Màn chờ
Phát ảnh/GIF lần lượt, giờ ở góc, ở giữa hoặc ẩn. Chưa có ảnh thì hiện đồng hồ lá rơi. Có thông báo thì tạm thoát rồi quay lại.

### Mạng và thời tiết
- Dock tự lấy Open-Meteo qua HTTPS 15 phút một lần, tự chỉnh giờ qua NTP. PC cũng gửi giờ khi cắm. Múi giờ Việt Nam.
- PC tắt mà còn điện: giờ, thời tiết, ảnh chờ, Zigbee vẫn chạy. Chỉ thông báo PC là dừng.

### Sóng và bộ nhớ
- Wi-Fi và Zigbee luôn chạy. **BLE chỉ bật khi mở "Đổi ảnh"**, tiết kiệm RAM và an toàn hơn. Zigbee ưu tiên kênh 25, và thử kênh khác nếu cần.
- Phân vùng ◆: 2 ô app 4 MB (giữ được cập nhật OTA sau này), vùng Zigbee, còn lại khoảng 7,8 MB cho ảnh.
- Mỗi GIF tối đa 1 MB, 160×128, 120 khung. File tải dở được xóa, không đè ảnh cũ.

## 5. App máy tính (Linux và Windows)
Một chương trình Python chạy nền giữ cổng USB, tự kết nối lại. Giao diện chỉ mở trên máy này (127.0.0.1, có mã phiên).

**Các màn:**
- **Tổng quan:** hình dock xem trước trực tiếp, nhiệt độ phòng, thời tiết, trạng thái kết nối.
- **Thông báo:** danh sách app đã từng gửi, công tắc cho từng app, chọn kêu hay im, ô gửi thử. Mặc định **tắt hết**, người dùng tự chọn. Nội dung không lưu ra đĩa.
  - Thêm app trước khi nó gửi: chọn từ danh sách app đã cài hoặc nhập tên. App do người dùng tự thêm bắt đầu **bật**, "Kêu"; app tự hiện khi gửi thông báo lần đầu bắt đầu **tắt**.
- **Thời tiết:** tìm và chọn khu vực.
- **Màn chờ:** kéo thả ảnh/GIF, cắt khung, xem trước đúng 160×128, sắp thứ tự, dung lượng còn lại thật.
- **Thiết bị:** ghép thiết bị ESP-NOW và Zigbee, đặt tên, bật/tắt, gỡ.
- **Cài đặt:** Wi-Fi (quét, nhập mật khẩu), hiển thị, khởi động cùng máy, nhật ký.
  - Ảnh nền app: chọn ảnh có sẵn, ảnh của bạn hoặc màu trơn, chỉnh độ mờ kính; lưu trên máy này.

**Hình thức** (bản Forest đã duyệt):
- Ảnh rừng, núi sương phủ kín cả cửa sổ; nội dung nằm trên vài tấm kính mờ lớn (nền kính mờ, viền nhạt), ít viền và đường kẻ, nhóm bằng khoảng trắng và kiểu chữ.
- Thanh bên chỉ có chữ, mục đang chọn đậm kèm vạch mảnh; không icon, không thẻ trắng đặc, không pill, không phụ đề trang trí. Màu kem/rêu/lá/nâu như vỏ và demo, một font Be Vietnam Pro, không gradient tím, không emoji.
- Bo góc 10 px (kính), 6 px (nút, ô nhập), 3 px (chi tiết nhỏ). Chữ đạt tương phản WCAG AA trên mọi nền có sẵn (kiểm trên điểm ảnh đã vẽ); người dùng đổi được ảnh nền và độ mờ kính, mức mờ thấp nhất tự nâng theo ảnh để chữ còn đọc được.
- **Làm bản mockup để người dùng duyệt trước khi code.**

**Đọc thông báo:** Linux qua D-Bus (thử được trên máy này). Windows qua API Notification Listener, người dùng phải cho phép một lần. Phần Windows **cần thử trên máy Windows thật**, và chỉ đọc được app có gửi thông báo hệ thống. Gói Windows đóng bằng PyInstaller trên máy Windows.

**USB:** JSON mỗi dòng, có số thứ tự, trả lời `ok`/`error`. Tốc độ 921600 để nạp 1 MB trong khoảng 20–30 giây (ước tính), thay vì khoảng 2 phút ở 115200. File gửi theo gói, có CRC32. Mở cổng có thể làm dock khởi động lại, app phải đợi `hello` rồi đồng bộ lại.

## 6. Trang điện thoại (BLE)
Trang tĩnh trên GitHub Pages (repo đang công khai). Kết nối → nhập mã 6 số trên dock → chọn ảnh/GIF → xem trước → gửi, có thanh tiến độ. Chỉ quản lý ảnh, không đụng Wi-Fi hay Zigbee. Ảnh chỉ đi từ điện thoại sang dock. Dùng ghép nối BLE có mã hóa.

## 7. Thiết bị ESP-NOW
Thêm ngày 2026-12-05, người dùng đồng ý.
- Board ESP32 bất kỳ (ESP32, S3, C3, C6...) gửi thẳng cho dock, không qua router. Dùng cho thiết bị tự làm: cảm biến (nhiệt, cửa), nút bấm, rơ-le.
- **Kênh:** khi dock đã nối router, ESP-NOW chạy đúng kênh của router. Board con tự dò kênh để tìm dock và dò lại khi mất liên lạc (router đổi kênh).
- **Ghép:** bấm "Ghép ESP-NOW" trên dock hoặc app, dock nhận yêu cầu ghép trong 60 giây. Sau đó chỉ nhận gói từ địa chỉ đã ghép, có mã hóa. Gói từ máy lạ bị bỏ. Số thiết bị mã hóa có giới hạn phần cứng: tra lại số đúng cho arduino-esp32 4.0 khi viết kế hoạch chi tiết.
- **Bản tin:** nhỏ, có phiên bản, số thứ tự và loại thiết bị (công tắc, cảm biến, nút). Lệnh bật/tắt có xác nhận và gửi lại như Zigbee. Quá 3 lần báo định kỳ không thấy thì hiện "Không phản hồi".
- **Phần quản lý thiết bị dùng chung** (danh sách, tên, trạng thái, lưu vào flash) làm ở chặng này, chặng Zigbee chỉ cắm thêm nguồn Zigbee vào.
- Repo có thêm firmware mẫu cho board con: `firmware/node_espnow/` (công tắc và cảm biến).
- Phải đo lại khi Wi-Fi, ESP-NOW, Zigbee cùng chạy: thông báo không trễ quá 2 s, không mất lệnh bật/tắt.

## 8. Zigbee
- Dock là coordinator (không cần H2). ESP32 thứ hai phải là C6 hoặc H2, chạy firmware "công tắc": một ngõ ra bật/tắt LED hoặc relay. Khôi phục từ code cũ trong git (commit a266deb).
- Tối đa 10 thiết bị ◆. Tên do người dùng đặt.
- Chưa có board thứ hai thì chỉ kiểm tra được dock lập mạng, **chưa kiểm tra được ghép và bật/tắt**.
- Không dùng cho bếp, máy sưởi. Điện 220 V phải qua relay đóng hộp có chuẩn an toàn.

## 9. Thứ tự làm
0. **Thử sức chứa:** LVGL + Wi-Fi + BLE + Zigbee + HTTPS cùng chạy trên board. Cần còn ít nhất 40 KB RAM khi tải nặng nhất và app dưới 4 MB. Không đạt thì theo thứ tự: tắt BLE khi không dùng, giảm bộ đệm, đổi LVGL sang cách vẽ nhẹ. Báo lại trước khi đi tiếp.
1. Mockup dock và app, người dùng duyệt.
2. Dock: 5 trang, nút, chỉnh sáng, cài đặt lưu được.
3. Wi-Fi, giờ, thời tiết.
4. App máy tính Linux và thông báo.
5. Ảnh/GIF qua USB và màn chờ.
6. BLE và trang điện thoại.
7. Thiết bị ESP-NOW.
8. Zigbee.
9. App trên Windows, đóng gói, chạy liên tục 24 giờ.

## 10. Kiểm tra
- Trên máy tính: test tự động cho giao thức, chuẩn hóa chữ, xử lý ảnh, lọc thông báo. Ảnh chụp từng trang dock.
- Trên board: rút cắm USB, mất Wi-Fi, sai mật khẩu, file hỏng, đầy bộ nhớ, rút điện lúc nạp.
- Người dùng xác nhận bằng mắt: màu màn, chữ, độ sáng.

## 11. Còn cần người dùng
1. Nhập mật khẩu mạng "402" (2.4 GHz, của người dùng) trong app khi tới bước 3.
2. (Xong) Dây LED đã nối GPIO 22.
3. 1–2 board ESP32 bất kỳ trước bước 7, board C6/H2 thứ hai trước bước 8, máy Windows trước bước 9.
4. Đồng ý trước khi commit, push và bật GitHub Pages.
