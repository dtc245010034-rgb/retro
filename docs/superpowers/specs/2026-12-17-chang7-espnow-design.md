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
