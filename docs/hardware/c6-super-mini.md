# ESP32-C6 Super Mini (board thử cho chặng 7 ESP-NOW và chặng 8 Zigbee)

Đọc bằng esptool 5.3.1 ngày 2026-12-08.

| Mục | Giá trị |
|---|---|
| Chip | ESP32-C6FH4 (QFN32), revision v0.2 |
| Tính năng | Wi-Fi 6, BLE 5, IEEE 802.15.4 (Zigbee/Thread), 1 nhân 160 MHz + nhân LP |
| Flash | 4 MB, **nằm trong chip** (FH4; mã hãng 0x46, thiết bị 0x4016) |
| PSRAM | Không có |
| Thạch anh | 40 MHz |
| Cổng USB | USB-Serial/JTAG gắn trong chip (VID:PID 303a:1001), hiện là `/dev/ttyACM0` |
| MAC | 1c:29:04:0a:fe:b8 (EUI-64 cho 802.15.4: 1c:29:04:ff:fe:0a:fe:b8) |
| Bảo mật | Secure Boot tắt, mã hóa flash tắt, eFuse khóa trống |
| Firmware | Lúc nhận: trống. Hiện nạp `firmware/supermini_rgb_test` (2026-12-08) |

## Khác với dock (C6 N16)
- Flash chỉ 4 MB, không phải 16 MB: **không dùng được** `firmware/retro/partitions.csv`. Dùng bảng phân vùng 4 MB riêng, ví dụ `Zigbee 4MB with spiffs` (end device) hoặc `Zigbee ZCZR 4MB with spiffs` (router/coordinator) của core 4.0.0.
- USB đi thẳng vào chip, không qua CH343: mở cổng **không** reset board như dock. Khi nạp, nếu không vào được chế độ nạp: giữ BOOT, nhấn RESET, thả BOOT.
- Arduino: board `esp32:esp32:esp32c6`, đặt `FlashSize=4M`, bật `CDCOnBoot=cdc` để `Serial` ra cổng USB.

## Chân
- **LED RGB WS2812 ở GPIO8: đã xác nhận** (2026-12-08, `rgbLedWrite(8, r, g, b)` đổi màu mượt, người dùng nhìn thấy).
- Nút BOOT: GPIO9. LED thường ở GPIO15: **đã xác nhận** (nhấp nháy, 2026-12-08).
- Nạp được bằng `arduino-cli compile --fqbn esp32:esp32:esp32c6:FlashSize=4M,CDCOnBoot=cdc,PartitionScheme=default -u -p /dev/ttyACM0 firmware/supermini_rgb_test`.
- GPIO12/13 là USB D-/D+: không dùng làm chân thường.
