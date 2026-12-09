# Chặng 6: gửi ảnh từ điện thoại qua Bluetooth (thiết kế ngắn)

Người dùng duyệt 2026-12-09. Bổ sung cho mục 6 của `2026-12-03-retro-dock-design.md`.

## Ý định
Người dùng muốn gửi ảnh/GIF cho màn chờ từ điện thoại Android mà không cần máy tính. Điện thoại là Android, dùng Chrome.

## Cách dùng
1. Trên dock: **Cài đặt → Ảnh từ điện thoại**. Dock bật BLE, quảng bá tên "Retro", hiện "Đang chờ điện thoại".
2. Trên điện thoại mở trang tĩnh (GitHub Pages, repo công khai), bấm **Nối dock**, chọn "Retro" trong khung chọn của Chrome. Chrome bắt bấm nút mỗi lần nối, không tự nối được.
3. Lần đầu ghép: dock hiện mã 6 số, người dùng gõ vào điện thoại (BLE ghép có mã hóa, passkey). Lần sau không phải gõ lại.
4. Trang hiện danh sách ảnh trên dock; chọn ảnh/GIF, cắt khung, xem trước, gửi có thanh tiến độ; xóa, đổi thứ tự.
5. Rời mục đó trên dock, hoặc 2 phút không dùng, thì BLE tắt và trả RAM.

## Phạm vi
- Có: chỉ quản lý ảnh (img_list, img_begin/chunk/end/abort, img_del, img_order).
- Không: Wi-Fi, Zigbee, cài đặt khác, thông báo. Ảnh chỉ đi từ điện thoại sang dock.
- Không làm (để sau): app Android riêng (chia sẻ ảnh → Retro). Phía dock không phải đổi khi thêm app này.

## Các cách đã cân nhắc
- **BLE bật khi cần (chọn):** chỉ bật trong mục "Ảnh từ điện thoại". Tiết kiệm khoảng 60 KB RAM lúc thường, không ai dò thấy dock. Đổi lại phải bấm vào mục đó trên dock mỗi lần gửi.
- BLE bật suốt: tiện hơn nhưng tốn RAM thường trực và luôn lộ thiết bị.
- App Android riêng: gửi bằng nút Chia sẻ, nhưng phải cài APK ngoài Play Store và tốn công hơn nhiều. Để nâng cấp sau.
- Chỉ ghép trong cài đặt Bluetooth của Android: không đủ, Android không có cách gửi ảnh tới thiết bị BLE như dock.

## Quyết định kỹ thuật
- Trang web chuyển ảnh sang RV1 ngay trên điện thoại (cắt 160×128, GIF tách khung, gộp khung theo thời gian, giới hạn 1 MB) theo đúng quy tắc của `pc_app/retro/imgconv.py` và `rv.py`. Có test so khớp byte với bản Python.
- Đường BLE dùng lại lệnh `img_*` JSON của chặng 5 (cùng mã lỗi). Gói BLE nhỏ hơn USB nên khối dữ liệu nhỏ hơn; dock xử lý lệnh qua cùng một chỗ với USB.
- Chỉ một phiên tải ảnh mỗi lúc: USB đang gửi thì BLE nhận "busy" và ngược lại.
- Tốc độ ước tính 1 MB mất 1–2 phút; sẽ đo thật.

## Rủi ro, làm trước
Chưa từng đo điện thoại nối BLE với dock. Việc đầu tiên: thử nhanh firmware BLE + trang web tối thiểu với điện thoại thật, đo RAM (cần minHeap ≥ 40 KB khi BLE bật cùng Wi-Fi và màn hình), tốc độ ghi, và ghép passkey. Không đạt thì báo lại trước khi làm tiếp.

## Để người làm tự quyết
Chi tiết GATT (UUID, đặc tính ghi/thông báo), cỡ khối, cách chia gói theo MTU, giao diện trang (theo phong cách Forest của app PC).

## Kết quả thử nhanh (2026-12-09, `firmware/spike_ble`, `web/spike-ble.html`, điện thoại Android + Chrome)
- Ghép passkey 6 số (DisplayOnly, bond + MITM + SC) chạy được. Mã ngẫu nhiên hết hạn ~30 s.
- MTU thỏa thuận 256; gói ghi tối đa 253 byte (ghi dài hơn bị cắt im lặng). Dùng gói 244 byte.
- Ghi không chờ xác nhận (WriteNR): 200 KB trong 2,0 s (98 KB/s), đủ byte, CRC khớp. 1 MB dự kiến dưới 1 phút kể cả ghi flash.
- RAM: BLE bật tốn ~46 KB; tắt trả lại (lần đầu giữ ~2 KB), 5 lần bật/tắt không rò.
- Đặc tính Notify phải khai `BLEPermission::None` (khai quyền đọc thì thư viện ẩn đi).
- Cần xử lý ở bản thật: Chrome báo "GATT operation already in progress" nếu chồng lệnh, trang phải xếp hàng/thử lại; kết nối cũ (Android giữ sau khi ghép) làm dock ngừng quảng bá, dock phải ngắt kết nối thừa; sau khi nạp firmware mới điện thoại bị hỏi mã lại.
- Chưa đo: RAM khi BLE cùng Wi-Fi + màn chờ phát ảnh trong firmware thật.
