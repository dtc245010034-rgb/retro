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

**Trước khi nối, bắt buộc làm:** nối tắt jumper **J1** trên PCB màn TFT, để màn nhận thẳng 3.3 V. Sau đó dán nhãn "3V3 ONLY" lên màn và không bao giờ cấp 5 V cho nó nữa.

---

## 2. Đường nguồn và tụ ổn áp

ESP32 chỉ có ít chân 3V3, mà có 4 module cần lấy nguồn. Vì vậy ta kéo 3V3 và GND sang breadboard mini rồi chia ra từ đó. Tụ cắm luôn trên breadboard.

```
                         BREADBOARD MINI
ESP32 3V3 ──đỏ──►  ┌─────────────────────────────┐
                   │ Hàng A (3V3): ● ● ● ● ● ●   │──► TFT VCC, TFT LED,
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
                         ┌──────── TFT ST7735 1.8" (J1 đã nối) ────────┐
 3V3 (qua breadboard) ───┤ VCC                                         │
 3V3 (qua breadboard) ───┤ LED                                         │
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

Nếu chưa dùng thẻ SD, chỉ cần nối **SD_CS → GPIO 5** (firmware giữ chân này ở mức HIGH để thẻ không chiếm bus). Ba chân SD còn lại để trống.

---

## 4. Bảng tra nhanh

| Module | Chân module | ESP32-C6 | Màu dây gợi ý |
|---|---|---|---|
| TFT | VCC, LED | 3V3 | đỏ |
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

---

## 6. (Tùy chọn) Thêm ESP32 thứ hai chỉ lo Zigbee

ESP32-C6 chỉ có một bộ phát 2.4 GHz cho cả Wi-Fi, BLE và Zigbee, nên ba sóng phải chia lượt nhau dùng. Thêm một board thứ hai chuyên chạy Zigbee thì:
- Zigbee luôn bật, không bị Wi-Fi tranh lượt, nên ghép thiết bị và nhận báo cửa mở ổn định hơn.
- C6 chính được rảnh tay cho Wi-Fi, BLE, màn hình và phát GIF.
- Hai board nói chuyện với nhau qua **UART**, chỉ cần 2 dây tín hiệu.

**Nên dùng:** **ESP32-H2 SuperMini** (khoảng 22×18 mm, chỉ có Zigbee/Thread và BLE, rẻ, ít tốn điện). Một con ESP32-C6 thứ hai cũng dùng được, nhưng to và tốn điện hơn.

### Nối dây (vẫn chỉ dùng 3.3 V)

```
ESP32-C6 (chính)                ESP32-H2 (Zigbee)
────────────────                ─────────────────
3V3 (breadboard) ─────đỏ─────►  3V3
GND (breadboard) ─────đen────►  GND
GPIO 1  (TX) ─────────────────►  RX  (GPIO 23 trên H2 SuperMini)
GPIO 0  (RX) ◄─────────────────  TX  (GPIO 24 trên H2 SuperMini)
GPIO 14 ──────────────────────►  EN / RST   (tùy chọn: để C6 khởi động lại H2 khi bị treo)
```

- **TX nối chéo sang RX, RX nối chéo sang TX.**
- **Chỉ dùng một nguồn:** H2 lấy nguồn 3V3 từ breadboard. **Không cắm USB vào H2** khi đã nối dây 3V3, trừ lúc nạp code (khi đó rút dây 3V3 ra trước).
- **Dòng điện:** H2 thêm khoảng 30–90 mA. Tổng dòng vẫn nằm trong khả năng của LDO trên board C6, nhưng vẫn nên kiểm tra mã IC LDO (mục 1).
- **Chọn chân:** GPIO 0, 1 và 14 trên C6 đang rảnh, không đụng chân USB, strapping hay flash. Số chân TX/RX của H2 phụ thuộc board, nên **xem lại sơ đồ chân in trên board H2 bạn mua**.

### Phân việc
| Board | Làm gì |
|---|---|
| C6 chính | Wi-Fi, BLE, màn hình, nút, buzzer, USB nối app PC. Chuyển lệnh Zigbee sang H2 |
| H2 | Coordinator Zigbee: lập mạng, ghép thiết bị, gửi lệnh bật/tắt, nhận báo trạng thái rồi gửi về C6 |

Hai board gửi cho nhau các dòng JSON qua UART 115200, cùng kiểu lệnh app PC đang dùng. Ví dụ C6 gửi `{"cmd":"zb","id":0,"on":true}`, H2 trả về `{"evt":"zb","id":2,"open":true}` khi cửa mở.

### Chỗ đặt trong hộp
H2 SuperMini nhỏ, có thể dán băng keo 2 mặt lên tấm đáy, cạnh breadboard. Anten của H2 nên quay ra xa ESP32-C6 và xa dây nguồn để hai anten không che sóng nhau.
