# Retro ESP32-C6: sơ đồ nối dây

Toàn bộ thiết bị chạy bằng **3.3 V**, nối bằng dây dupont, không cần hàn.
Sơ đồ chân khớp với `firmware/retro/retro.ino`.

---

## 1. Chuẩn bị

| Món | Số lượng | Ghi chú |
|---|---|---|
| Breadboard mini 170 lỗ (loại 35×47 mm) | 1 | Làm "ổ cắm chung" cho 3V3 và GND, cắm tụ vào đây |
| Tụ hóa **470 µF 10 V** | 1 | Loại 220 µF cũng được. Đường kính khoảng 8 mm |
| Dây dupont cái–đực, cái–cái | khoảng 25 sợi | **Đỏ = 3V3, đen = GND**, các màu khác dùng cho tín hiệu |

**Jumper J1 trên màn TFT: để hở, không cần hàn.** Màn đã chạy tốt với VCC = 3.3 V. Nếu sau này có nối J1 thì tuyệt đối không cấp 5 V cho màn.

---

## 2. Đường nguồn và tụ ổn áp

ESP32 chỉ có ít chân 3V3, mà có 4 module cần lấy nguồn. Vì vậy ta kéo 3V3 và GND sang breadboard mini rồi chia ra từ đó. Tụ cắm luôn trên breadboard.

```
                         BREADBOARD MINI
ESP32 3V3 ──đỏ──►  ┌─────────────────────────────┐
                   │ Hàng A (3V3): ● ● ● ● ● ●   │──► TFT VCC,         
                   │                │            │    DHT11 VCC, Buzzer VCC
                   │             ┌──┴──┐         │
                   │             │ TỤ  │ 470µF   │
                   │             │  +  │ chân dài│ ← cắm vào hàng 3V3
                   │             │  −  │ chân ngắn│ ← cắm vào hàng GND
                   │             └──┬──┘         │
ESP32 GND ──đen──► │ Hàng B (GND): ● ● ● ● ● ●   │──► GND của TFT, DHT11,
                   └─────────────────────────────┘    Buzzer, 3 nút
ESP32 5V  ──► ĐỂ TRỐNG, không nối gì
```

### Cắm tụ hóa đúng chiều (quan trọng)
- **Chân dài = (+)** cắm vào hàng **3V3**.
- **Chân ngắn = (−)**, phía thân tụ có **vạch trắng hoặc xám in dấu "−"**, cắm vào hàng **GND**.
- Cắm ngược chiều thì tụ sẽ nóng, phồng và có thể nổ. **Kiểm tra 2 lần trước khi cắm USB.**
- Tụ nên đặt gần chỗ chia dây ra màn và buzzer. Đây là hai tải lấy dòng giật nhiều nhất, cùng với Wi-Fi.

> **Tác dụng của tụ:** khi Wi-Fi phát, ESP32 lấy xung dòng khoảng 350 mA trong thời gian rất ngắn. Tụ xả điện bù vào lúc đó, giữ cho đường 3.3 V không bị tụt, nên ESP32 không tự reset và màn không nháy.

---

## 3. Sơ đồ nối dây tổng

```
 ESP32-C6 (MUSE LAB)                              MODULE
 ───────────────────                              ──────
                         ┌──────── TFT ST7735 1.8" (J1 để hở) ─────────┐
 3V3 (qua breadboard) ───┤ VCC                                         │
 GPIO 22 ────────────────┤ LED                                         │
 GND (qua breadboard) ───┤ GND                                         │
 GPIO 18 ────────────────┤ CS                                          │
 GPIO 7  ────────────────┤ RESET                                       │
 GPIO 6  ────────────────┤ A0 (DC)                                     │
 GPIO 19 ────────────┬───┤ SDA (MOSI)                                  │
 GPIO 21 ──────────┬─┼───┤ SCK                                         │
                   │ │   │ ── khe thẻ SD (hàng chân phía bên kia) ──   │
 GPIO 5  ──────────┼─┼───┤ SD_CS                                       │
                   │ └───┤ SD_MOSI   (cùng dây với SDA)                │
 GPIO 20 ──────────┼─────┤ SD_MISO                                     │
                   └─────┤ SD_SCK    (cùng dây với SCK)                │
                         └─────────────────────────────────────────────┘

                         ┌──────── DHT11 module ────────┐
 3V3 (qua breadboard) ───┤ +  (VCC)                     │
 GPIO 10 ────────────────┤ S  (DATA)                    │
 GND (qua breadboard) ───┤ −  (GND)                     │
                         └──────────────────────────────┘

                         ┌──────── Buzzer thụ động module ────────┐
 3V3 (qua breadboard) ───┤ VCC                                    │
 GPIO 4  ────────────────┤ I/O                                    │
 GND (qua breadboard) ───┤ GND                                    │
                         └────────────────────────────────────────┘

                         ┌──────── 3 nút nhấn 12×12 ────────┐
 GPIO 2  ────────────────┤ Nút TRÁI  ──── chân chéo ──► GND │
 GPIO 3  ────────────────┤ Nút OK    ──── chân chéo ──► GND │
 GPIO 11 ────────────────┤ Nút PHẢI  ──── chân chéo ──► GND │
                         └──────────────────────────────────┘
```

**Dây dùng chung:** SDA với SD_MOSI, và SCK với SD_SCK, đều là cùng một tín hiệu. Có 2 cách nối:
- Nối thêm một đoạn dupont cái–cái ngay trên header của màn, từ SDA sang SD_MOSI và từ SCK sang SD_SCK.
- Hoặc kéo cả hai dây về cùng một hàng trên breadboard rồi nối một dây duy nhất về ESP32.

**Dock này không dùng thẻ SD** (hàng chân SD chưa hàn): bỏ qua cả 4 dây SD.

---

## 4. Bảng tra nhanh

| Module | Chân module | ESP32-C6 | Màu dây gợi ý |
|---|---|---|---|
| TFT | VCC | 3V3 | đỏ |
| TFT | LED (đèn nền) | GPIO 22 nối thẳng (đã thử, sáng tốt) | |
| TFT | GND | GND | đen |
| TFT | CS | GPIO 18 | vàng |
| TFT | RESET | GPIO 7 | cam |
| TFT | A0 / DC | GPIO 6 | xanh lá |
| TFT | SDA + SD_MOSI | GPIO 19 | xanh dương |
| TFT | SCK + SD_SCK | GPIO 21 | tím |
| TFT | SD_MISO | GPIO 20 | xám |
| TFT | SD_CS | GPIO 5 | trắng |
| DHT11 | + / S / − | 3V3 / GPIO 10 / GND | đỏ / nâu / đen |
| Buzzer | VCC / I/O / GND | 3V3 / GPIO 4 / GND | đỏ / cam / đen |
| Nút trái | 2 chân chéo | GPIO 2 và GND | |
| Nút OK | 2 chân chéo | GPIO 3 và GND | |
| Nút phải | 2 chân chéo | GPIO 11 và GND | |

**Nút 4 chân:** hai chân nằm cùng cạnh dài (cách nhau 12.7 mm) luôn thông với nhau, nên phải dùng **2 chân nằm chéo** nhau.

---

## 5. Kiểm tra trước khi cắm USB

1. Tụ: **chân dài nằm ở hàng 3V3**, vạch "−" quay về phía hàng GND.
2. Dùng đồng hồ vạn năng ở thang đo thông mạch (tít), đo giữa 3V3 và GND: chỉ được kêu một tiếng rất ngắn lúc tụ nạp, **không được kêu liên tục**.
3. Chân **5V** của ESP32 không nối với dây nào.
4. Cắm USB, đo 3V3 trên breadboard được khoảng **3.25–3.35 V**.
5. Sau 5 phút chạy, sờ thử tụ và IC ổn áp trên board ESP32: chỉ ấm nhẹ là ổn.

**Tránh các chân sau:** GPIO 12/13 (USB), 16/17 (UART0), 8/9/15 (strapping), 24–30 (flash).
