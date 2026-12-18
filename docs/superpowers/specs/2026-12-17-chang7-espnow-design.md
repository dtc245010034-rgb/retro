# Chặng 7: công tắc ESP-NOW (thiết kế ngắn)

Người dùng duyệt 2026-12-17. Bổ sung cho mục 7 của `2026-12-03-retro-dock-design.md`.

## Ý định
Bật/tắt thiết bị từ dock qua ESP-NOW. Hiện chưa có rơ-le hay thiết bị thật: board ESP32-C6 Super Mini (cắm sạc riêng, không nối máy tính) dùng LED màu trên board làm "thiết bị".

## Công tắc (board Super Mini, `firmware/node_espnow/`)
- LED WS2812 ở GPIO8: bật/tắt và 7 màu: trắng, đỏ, cam, vàng, xanh lá, xanh dương, tím.
- Nút BOOT (GPIO9): bấm nhanh = bật/tắt; giữ 3 s = chế độ ghép (đèn nháy xanh dương, 60 s).
- Nhớ trạng thái và màu trong NVS; mất điện cắm lại như cũ.
- Tự dò kênh (1–13) tìm dock; dò lại khi mất liên lạc (router đổi kênh).
- Báo trạng thái khi đổi và định kỳ.

## Dock, trang Thiết bị
- Danh sách: tên (mặc định "Đèn 1", "Đèn 2"...), Bật/Tắt, chấm màu, "Không phản hồi" khi quá 3 lần báo định kỳ không thấy.
- OK trên một thiết bị → chi tiết: Bật/Tắt, Đổi màu (mỗi OK sang màu kế), Quên thiết bị.
- Dòng cuối "Ghép thiết bị mới": dock nhận ghép 60 s; giữ BOOT trên board; dock hỏi "Thêm Đèn N?", OK để thêm.
- Lệnh có xác nhận, gửi lại tối đa 3 lần. Bấm tay trên board thì dock cập nhật trong ~1 s.
- Chỉ nhận gói đã mã hóa từ thiết bị đã ghép; gói lạ bỏ qua.
- Danh sách thiết bị lưu flash, viết dùng chung để chặng 8 (Zigbee) cắm thêm nguồn.

## Không làm ở chặng này
Đổi tên, điều khiển từ app PC, rơ-le/thiết bị thật, cảm biến.

## Các cách đã cân nhắc
- **LED trên board làm thiết bị (chọn):** thử được ngay, không cần phần cứng thêm; chừa chỗ gắn rơ-le sau.
- Gắn rơ-le/MOSFET ngay: người dùng chưa có module.
- Điều khiển cả từ app PC: để sau để chặng gọn.

## Rủi ro, làm trước
Chưa đo ESP-NOW trên dock. Thử nhanh trước: ghép có mã hóa (LMK), dò kênh khi dock đang nối router, độ trễ bật/tắt, RAM khi chạy cùng Wi-Fi + màn hình. Tra giới hạn số peer mã hóa của arduino-esp32 4.0. Không đạt thì báo lại trước khi viết kế hoạch.

## Kết quả thử nhanh (2026-12-18, `firmware/spike_espnow_dock`, `firmware/spike_espnow_node`)
- Ghép X25519 (PSA crypto của core 4.0) + LMK = SHA-256(bí mật || "retro-espnow-v1")[0..15]: giữ BOOT 3 s, xong trong ~1 s, khóa không bay qua sóng. Lưu ý: ECDH không xác thực, nên phải có cửa sổ 60 s + xác nhận trên dock.
- Lệnh dock → công tắc → xác nhận trạng thái (có mã hóa): 6–12 ms đi về; 7 màu + tắt đều đúng. Bấm nút trên board: dock nhận ngay.
- Dock đổi kênh 6 → 11: công tắc nhận ra sau 3 lần báo định kỳ hỏng (~30 s), dò lại kênh và thấy dock sau 303 ms.
- Giới hạn core 4.0: tối đa 7 peer ESP-NOW có mã hóa (`CONFIG_ESP_WIFI_ESPNOW_MAX_ENCRYPT_NUM=7`, dùng chung khóa phần cứng với soft-AP).
- RAM bản thử (không Wi-Fi router, không màn hình): ESP-NOW + PSA tốn ~400 byte sau khi ghép. Chưa đo trong firmware thật cùng Wi-Fi nối router; làm ở kế hoạch.
- Ack tầng MAC có ngay cả khi bên nhận không giải mã được (dock chưa ghép), nên "gửi thành công" chỉ có nghĩa là có máy đúng MAC trên kênh đó; xác nhận thật phải là gói trả lời có mã hóa.

## Thử nhanh Zigbee (2026-12-18, `firmware/spike_zigbee_dock`, `firmware/spike_zigbee_node`): CHƯA ĐẠT
- Dock (coordinator) lập mạng được (kênh 25, cả khi xóa sạch mạng cũ), mở ghép 180 s, ghi nhận "ZDO Device Authorized" khi board xin vào.
- Board (end device) không bao giờ vào xong: ~10 s sau khi dò thì nhận tín hiệu leave kiểu 0, thư viện factory reset và khởi động lại, lặp mãi.
- Hai ví dụ chính thức không sửa (Zigbee_Color_Dimmer_Switch + Zigbee_Color_Dimmable_Light) cũng hỏng y vậy. Đổi vai (Super Mini làm coordinator, dock làm đèn): dock báo "Commissioning failed (status: 3)" liên tục.
- Kết luận tạm: nghi lỗi thư viện Zigbee của arduino-esp32 4.0.0 (bộ SDK mới `ezb_`), không phải code của dự án. Hướng thử: core 3.3.x trong thư mục Arduino riêng cho hai bản thử; tra/báo issue upstream.
- RAM dock lúc coordinator chạy (chưa Wi-Fi): còn ~320 KB trống; với Wi-Fi + ESP-NOW: ~267 KB.

## Thử lại Zigbee với core 3.3.13 (2026-12-18): ĐẠT
- Core 3.3.13 cài riêng ở `~/.arduino-core33` (arduino-cli `--config-file ~/.arduino-core33/cli.yaml`), không đụng core 4.0 của Retro.
- Ví dụ chính thức 3.3 và bản thử của dự án đều ghép được: board vào mạng sau ~2,9 s, bind ngay.
- Bẫy: end device nhớ mạng cũ và chỉ cố vào lại mạng đó (báo "Commissioning failed"); phải factory reset phía board (giữ BOOT / lệnh) trước khi ghép với mạng mới. Bảng phân vùng khác nhau trên dock = mạng khác.
- Lệnh bật/tắt và màu từ dock tới đèn: ~100–150 ms (đèn chuyển màu mượt qua vài bước). Người dùng thấy LED sáng đỏ theo lệnh (2026-12-18). Khi ESP-NOW phát 200 byte mỗi 20 ms cùng lúc: độ trễ như cũ.
- RAM dock: Zigbee coordinator còn ~314 KB; thêm Wi-Fi + ESP-NOW còn ~261 KB.
- Dock dùng bảng `zigbee_zczr_8MB` (kết thúc 0x800000, không đụng vùng ảnh 0x810000 và NVS 0xFD0000 của Retro).
- **Xung đột cần quyết:** Retro dùng API BLE mới chỉ có ở core 4.0, còn Zigbee chỉ chạy được trên core 3.3. Chặng 8 phải chọn: chờ/báo lỗi core 4.x, hoặc chuyển BLE sang API của 3.3.
