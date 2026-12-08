# Chặng 4: App Linux và thông báo — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** App chạy nền trên Linux giữ cổng USB của dock, chuyển thông báo của những app người dùng bật sang dock, và có giao diện web kiểu Forest (đã duyệt ở `mockup/app.html`) để chọn app, khu vực thời tiết, Wi-Fi và hiển thị.

**Architecture:** Một tiến trình Python 3.12 (`pc_app/retro/`) chạy asyncio. Có ba khối độc lập:
- `link`: cổng USB, tự nối lại, chờ `hello`, gửi lệnh có `id` và nhận trả lời.
- `notif`: nghe D-Bus `org.freedesktop.Notifications.Notify` bằng chế độ monitor, lọc theo danh sách app.
- `web`: aiohttp chỉ nghe `127.0.0.1`, cần mã phiên, phục vụ giao diện tĩnh và WebSocket sự kiện.

Giao diện là HTML/CSS/JS thuần, dựng lại từ `mockup/app.html` và không dùng framework.

**Tech Stack:** Python 3.12, aiohttp, pyserial-asyncio, dbus-next, pytest + pytest-asyncio; HTML/CSS/JS thuần.

**Spec:** `docs/superpowers/specs/2026-12-03-retro-dock-design.md` mục 5 (App máy tính). Lộ trình tổng ở `docs/superpowers/plans/2026-12-03-retro-dock-plan.md`. Giao thức dock: `firmware/retro/src/proto.h`, `proto.cpp` (fw 0.5).

## Global Constraints
- **App chưa bật không bao giờ lọt sang dock.** App tự hiện khi gửi lần đầu thì mặc định **tắt**; app người dùng tự thêm thì mặc định **bật**, chế độ "Kêu".
- **Nội dung thông báo không ghi ra đĩa:** không vào log, không vào file cấu hình. File cấu hình chỉ lưu tên app, bật/tắt, kêu/im.
- **Mật khẩu Wi-Fi** chỉ đi thẳng từ ô nhập tới lệnh `wifi_add`: không log, không lưu, không giữ trong bộ nhớ sau khi gửi xong.
- **Giao diện web** chỉ nghe `127.0.0.1`, cổng ngẫu nhiên. Mọi yêu cầu phải mang mã phiên ngẫu nhiên 32 byte (cookie `HttpOnly`, `SameSite=Strict`). Kiểm tra `Origin` với WebSocket.
- **USB** 921600 baud, mỗi dòng một JSON. Đọc theo khối, **không** dùng `readline()` từng byte vì CH343 làm rớt dữ liệu. Mở cổng có thể làm dock khởi động lại, nên phải chờ `{"evt":"hello"}` (tối đa 5 s) rồi mới gửi. Sau `hello` gửi `time{epoch}`.
- **Rút cắm USB:** tự nối lại trong 5 s sau khi cắm lại, không cần khởi động lại app. Cổng nhận diện theo VID:PID `1a86:55d3` (CH343), **không** nhận Super Mini `303a:1001`.
- **Chữ gửi sang dock:** dock tự lọc bằng `cleanText`. App cắt `app` ≤ 32 byte, `sender` ≤ 64 byte, `body` ≤ 1024 byte theo UTF-8, không cắt giữa ký tự.
- **Hình thức** đúng bản Forest đã duyệt. Bo góc 10/6/3 px, một font Be Vietnam Pro (đóng kèm, không tải từ mạng), không emoji, không icon trên thanh bên. Chữ đạt WCAG AA (dùng lại cách kiểm của `mockup/verify.py`).
- **Cấu hình** lưu ở `~/.config/retro/config.json`, ghi kiểu nguyên tử (ghi file tạm rồi `rename`). Ảnh nền người dùng chọn chép vào `~/.config/retro/bg/`.
- Commit sau mỗi task trên `retro-dock`, không push, không dòng ghi công.

## Review Focus
1. **Thông báo dồn dập** (một app gửi 50 cái trong 1 s): dock không treo, app không chiếm hết CPU; bỏ bớt thông báo cũ theo hàng đợi tối đa 20, giống giới hạn trên dock (Task 13).
2. **Rút USB giữa lúc đang gửi lệnh**: lệnh đó trả lỗi rõ ràng; giao diện hiện "Mất kết nối dock"; cắm lại thì tự nối, không cần thao tác (Task 12, 15).
3. **Tên app có dấu, trùng tên khác hoa thường, hoặc rỗng** (`notify-send` không có `-a`): khớp đúng app, app rỗng hiện là "Không rõ", không lọt khi đang tắt (Task 13).
4. **Mở giao diện từ trang web khác** (CSRF, WebSocket từ origin lạ): bị từ chối (Task 12).
5. **File cấu hình hỏng hoặc bị sửa tay sai kiểu**: app vẫn chạy với mặc định, báo trong nhật ký, không ghi đè mất danh sách app chừng nào người dùng chưa đổi gì (Task 13).

---

### Task 12: Lõi app — cổng USB và máy chủ web

**Files:**
- Create: `pc_app/retro/__init__.py`, `link.py`, `web.py`, `config.py`, `__main__.py`
- Create: `pc_app/requirements.txt`, `pc_app/run.sh`
- Test: `pc_app/tests/test_link.py`, `test_web.py`, `test_config.py`, `pc_app/tests/fakedock.py` (dock giả qua cặp pty, trả lời như fw 0.5)

**Interfaces:**
- Produces:
  ```python
  class Link:  # link.py
      def __init__(self, find_port: Callable[[], str | None], baud: int = 921600): ...
      async def run(self) -> None                         # vong lap: tim cong, mo, cho hello, doc; mat thi thu lai moi 1 s
      async def cmd(self, cmd: str, timeout: float = 3.0, **kw) -> dict   # gan id; LinkDown neu chua noi; DockError(err, key) neu ok:false
      connected: bool
      def on_event(self, cb: Callable[[dict], None]) -> None              # su kien {"evt":...} va trang thai {"evt":"link","up":bool}
  def find_dock_port() -> str | None                      # theo VID:PID 1a86:55d3
  class Config:  # config.py
      @staticmethod
      def load(path: Path) -> "Config"                    # hong/sai kieu -> mac dinh + ghi nhat ky; khong ghi de file hong cho toi lan save()
      def save(self) -> None                              # nguyen tu
      apps: dict[str, AppRule]                            # AppRule(enabled: bool, sound: bool, added_by_user: bool)
      bg: BgSetting; port_override: str | None
  def make_app(link: Link, cfg: Config, token: str) -> aiohttp.web.Application   # web.py
  ```
- REST (mọi route đều cần cookie phiên):
  - `GET /api/status`: chuyển tiếp `status` của dock, cộng `link: bool`.
  - `POST /api/dock/set`: chuyển tiếp `set`.
  - `POST /api/wifi/add {ssid, pass}`, `POST /api/wifi/forget`, `POST /api/wifi/scan`, `GET /api/wifi/list`.
  - `GET /ws`: WebSocket đẩy sự kiện dock và `link`.
- Khởi động: in ra đúng một dòng `Retro: http://127.0.0.1:<port>/?t=<token>` rồi mở trình duyệt. `?t=` đổi thành cookie và chuyển hướng về `/` để token không nằm lại trên thanh địa chỉ.

- [ ] **Step 1: Test với dock giả:**
  - `cmd("status")` trả dict.
  - Dock giả gửi rác ROM rồi `hello` khi mở cổng: `Link` chỉ gửi lệnh sau `hello`, và gửi `time` có `epoch` lệch giờ máy không quá 1 s.
  - Dock giả đóng pty giữa lúc đang chờ trả lời: lệnh đó ném `LinkDown`, `connected` thành `False`, có sự kiện `link up=False`. Mở lại thì nối lại trong 5 s và có sự kiện `link up=True`.
  - Gửi liền 200 lệnh: nhận đủ 200 trả lời, đúng `id`.
  - Trả lời `ok:false,key:"theme"` ném `DockError` có `key=="theme"`.
- [ ] **Step 2: Test web:**
  - Thiếu cookie: 403.
  - `?t=` sai: 403. `?t=` đúng: có cookie, chuyển hướng 302 về `/`.
  - WebSocket với `Origin: http://evil.example`: bị từ chối.
  - `POST /api/wifi/add` với mật khẩu `"matkhau123"`: chuỗi này không có trong bất kỳ dòng log nào (bắt bằng `caplog`).
  - Máy chủ chỉ nghe `127.0.0.1`.
- [ ] **Step 3: Test config:**
  - File không phải JSON: dùng mặc định, file gốc giữ nguyên byte.
  - `apps` sai kiểu: bỏ qua mục sai, giữ mục đúng.
  - `save()` khi đĩa đầy (giả bằng monkeypatch `os.replace` ném lỗi): file cũ còn nguyên.
- [ ] **Step 4:** Chạy `cd pc_app && python -m pytest -q`. Expected: FAIL.
- [ ] **Step 5:** Viết code. `run.sh` tạo venv trong `pc_app/.venv` (đưa vào `.gitignore`), cài `requirements.txt`, chạy `python -m retro`.
- [ ] **Step 6:** Chạy test. Expected: PASS. Commit.

### Task 13: Bắt thông báo Linux và lọc theo app

**Files:**
- Create: `pc_app/retro/notif.py`, `pc_app/retro/apps.py` (danh sách app đã cài từ file `.desktop`)
- Modify: `web.py`, `config.py`
- Test: `pc_app/tests/test_notif.py`, `test_apps.py`

**Interfaces:**
- Produces:
  ```python
  @dataclass
  class Note: app: str; sender: str; body: str; sound: bool
  class Filter:   # thuan tuy
      def __init__(self, cfg: Config): ...
      def decide(self, app_name: str, summary: str, body: str) -> Note | None   # None = khong gui; app moi -> them vao cfg (tat) va bao "app moi"
  def app_key(name: str) -> str        # NFC + casefold + strip; rong -> "" (hien "Khong ro")
  class NotifyMonitor:  # dbus-next, BecomeMonitor tren session bus, chi member Notify
      async def run(self, on_note: Callable[[str, str, str], Awaitable[None]]) -> None
  def installed_apps() -> list[tuple[str, str]]   # (ten hien thi, ten app) tu /usr/share/applications va ~/.local/share/applications; bo NoDisplay=true
  class Sender:   # hang doi toi da 20, bo cai cu nhat khi day, gui tuan tu qua Link.cmd("notify", app=, sender=, body=, beep=)
  ```
- Gửi `sender` = summary, `body` = body đã bỏ thẻ markup (`<b>`, `<i>`, `<a href>`…) và đổi thực thể HTML (`&amp;` → `&`). Cắt theo byte như Global Constraints.
- REST:
  - `GET /api/apps`: danh sách app, kèm `seen` (đã từng gửi trong phiên này).
  - `POST /api/apps {name, enabled, sound}`.
  - `POST /api/apps/add {name}`: thêm app với `enabled=true`, `sound=true`.
  - `DELETE /api/apps/<name>`.
  - `GET /api/apps/installed`.
  - `POST /api/notify/test`: gửi một thông báo thử, không qua bộ lọc.
- WebSocket đẩy `{"evt":"app_seen","name":..}` khi có app mới.

- [ ] **Step 1: Test `Filter`:**
  - App lạ `"Telegram"`: `decide` trả `None`, cfg có `Telegram` với `enabled=False, added_by_user=False`.
  - Bật app rồi gửi lại: trả `Note`.
  - `"telegram"` và `"Telegram"` khớp cùng một app.
  - `"Tiếng Việt"` dạng NFD khớp dạng NFC.
  - App rỗng: khóa `""`, mặc định tắt.
  - App người dùng tự thêm: `enabled=True, sound=True`.
  - Tắt "Kêu": `Note.sound == False`.
  - Body `"<b>Hoa</b> &amp; Lan"` thành `"Hoa & Lan"`.
  - Body 5000 byte toàn chữ có dấu: cắt còn ≤ 1024 byte, UTF-8 hợp lệ.
- [ ] **Step 2: Test `Sender`:** 50 note đưa vào trong lúc `Link` giả chậm 100 ms mỗi lệnh. Hàng đợi không vượt 20, cái cũ nhất bị bỏ, thứ tự gửi giữ nguyên. `LinkDown` khi đang gửi thì bỏ note đó, không ném ra ngoài.
- [ ] **Step 3: Test D-Bus thật** (đánh dấu `@pytest.mark.dbus`, bỏ qua nếu không có `dbus-run-session`): trong `dbus-run-session`, `NotifyMonitor` nhận được `notify-send -a ThuRetro "Tiêu đề" "Nội dung"`. Có test kèm theo khẳng định không ghi file nào trong `~/.config/retro` ngoài `config.json`, và `config.json` không chứa chữ "Nội dung".
- [ ] **Step 4: Test `installed_apps`** trên thư mục `.desktop` giả: bỏ `NoDisplay=true`, lấy `Name[vi]` nếu có.
- [ ] **Step 5:** Chạy. Expected: FAIL. Viết code. Chạy. Expected: PASS. Commit.

### Task 14: Giao diện web Forest

**Files:**
- Create: `pc_app/retro/static/index.html`, `app.css`, `app.js`, `fonts/` (Be Vietnam Pro woff2), `bg/` (ảnh nền có sẵn, lấy từ `mockup/assets`)
- Modify: `web.py` (route tĩnh, `GET/POST /api/bg`, `POST /api/bg/upload` tối đa 8 MB, chỉ JPEG/PNG/WebP, kiểm bằng byte đầu file), `config.py`
- Test: `pc_app/tests/test_ui.py` (Playwright Chromium nếu có, không có thì bỏ qua), `pc_app/tests/verify_ui.py` (tương phản, bo góc, font, theo cách của `mockup/verify.py`)

**Interfaces:**
- Consumes: REST và WebSocket của Task 12 và 13.
- Màn trong chặng này:
  - **Tổng quan:** hình dock xem trước dựng bằng HTML theo dữ liệu `status` (trang, giờ, nhiệt độ, thời tiết), trạng thái kết nối dock và Wi-Fi.
  - **Thông báo:** danh sách app, công tắc bật/tắt, Kêu/Im, ô "Thêm app" (gợi ý từ app đã cài hoặc gõ tên), nút gửi thử.
  - **Thời tiết:** ô tìm khu vực bằng API geocoding của Open-Meteo (`https://geocoding-api.open-meteo.com/v1/search?name=…&language=vi&count=8`, gọi từ backend). Chọn một kết quả thì gửi `set{lat,lon,city}`.
  - **Cài đặt:**
    - Wi-Fi: quét, danh sách mạng, ô mật khẩu `type=password`, quên mạng.
    - Hiển thị: độ sáng, bộ màu, giờ 12/24, màn chờ, âm báo, chỉnh nhiệt độ.
    - Ảnh nền app: ảnh có sẵn, ảnh của bạn hoặc màu trơn, chỉnh độ mờ kính.
    - Nhật ký: 200 dòng gần nhất, không có nội dung thông báo.
  - **Màn chờ** và **Thiết bị:** có mục trên thanh bên, nội dung ghi "Có ở bản sau", không có nút giả.
- Mất dock: dải báo "Mất kết nối dock — đang thử lại", các nút gửi lệnh bị khóa.

- [ ] **Step 1: Test UI** (Playwright, chạy với backend thật cộng dock giả của Task 12):
  - Bật app "Telegram" thì `/api/apps` đổi theo.
  - Gửi thử thì dock giả nhận `notify`.
  - Ô mật khẩu Wi-Fi là `type=password`, và sau khi gửi thì ô được xóa.
  - Dock giả đóng cổng thì hiện dải "Mất kết nối dock".
  - Tìm "Đà Lạt" (geocoding giả) rồi chọn thì dock giả nhận `set` có `city`.
- [ ] **Step 2: `verify_ui.py`:**
  - Tương phản AA trên mọi ảnh nền có sẵn, ở độ mờ kính thấp nhất cho phép.
  - Không có `border-radius` ngoài 10/6/3 px.
  - Không tải font từ mạng.
  - Không có emoji.
- [ ] **Step 3:** Chạy. Expected: FAIL. Viết giao diện, bám sát `mockup/app.html`. Chạy. Expected: PASS.
- [ ] **Step 4:** Chụp ảnh 4 màn (1280×800) gửi người dùng duyệt. Commit.

### Task 15: Chạy nền, khởi động cùng máy, thử thật

**Files:**
- Create: `pc_app/retro/autostart.py`, `pc_app/install.sh`
- Modify: `web.py` (`POST /api/autostart {on}`), `context.md`
- Test: `pc_app/tests/test_autostart.py`

**Interfaces:**
- Khởi động cùng máy: file `~/.config/autostart/retro.desktop` chạy `pc_app/run.sh --no-browser`.
- Chống chạy hai bản: khóa file `~/.config/retro/lock`. Bản thứ hai chỉ mở trình duyệt tới bản đang chạy rồi thoát.
- `install.sh`: tạo venv, cài gói, thêm lối tắt `~/.local/share/applications/retro.desktop`.

- [ ] **Step 1: Test:**
  - Bật tự khởi động thì tạo đúng file `.desktop` có `Exec` trỏ đúng đường dẫn tuyệt đối. Tắt thì xóa file.
  - Bản thứ hai thấy khóa thì thoát với mã 0.
- [ ] **Step 2:** Chạy, viết code, chạy. Expected: PASS. Commit.
- [ ] **Step 3: Thử thật trên máy có dock** (agent đảm bảo dock đang cắm, VID `1a86`):
  - `pc_app/run.sh` mở giao diện.
  - Bật app "ThuRetro" rồi chạy `notify-send -a ThuRetro "Thử" "Nội dung có dấu"`: thông báo hiện trên dock trong 2 s.
  - App "Khac" đang tắt thì không lên dock.
  - Gửi 50 thông báo liền: dock không treo.
  - Rút USB 10 s rồi cắm lại: tự nối lại trong 5 s.
- [ ] **Step 4: Người dùng xác nhận:**
  - Chọn app thật (Zalo/Telegram/Thunderbird…) và thấy thông báo lên dock.
  - Đổi khu vực thời tiết.
  - Đổi Wi-Fi từ app: người dùng tự gõ mật khẩu.
  - Đổi ảnh nền app.
  - Khởi động lại máy thì app tự chạy.
- [ ] **Step 5:** Cập nhật `context.md` và sổ tiến độ, commit.
