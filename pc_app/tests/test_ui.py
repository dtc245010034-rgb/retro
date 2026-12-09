"""Test giao dien bang Playwright Chromium voi backend that + dock gia. Khong co Playwright/Chromium thi bo qua."""
import time

import pytest

try:
    from playwright.sync_api import sync_playwright
except ImportError:  # pragma: no cover
    sync_playwright = None

from uiharness import Harness

pytestmark = pytest.mark.skipif(sync_playwright is None, reason="chua cai playwright (pip install playwright)")


@pytest.fixture
def ui(tmp_path):
    h = Harness(tmp_path)
    url = h.start()
    with sync_playwright() as p:
        try:
            br = p.chromium.launch()
        except Exception as e:  # chua tai Chromium: python -m playwright install chromium
            h.stop()
            pytest.skip("khong mo duoc Chromium cua Playwright: %s" % str(e).splitlines()[0])
        ctx = br.new_context(viewport={"width": 1280, "height": 800}, locale="vi-VN")
        page = ctx.new_page()
        page.remote = []
        page.on("request", lambda r: page.remote.append(r.url) if not r.url.startswith(("http://127.0.0.1", "data:", "blob:")) else None)
        page.errors = []
        page.on("pageerror", lambda e: page.errors.append(str(e)))
        page.goto(url)
        page.wait_for_selector("#side-foot b:has-text('Dock đã nối')")
        yield page, h
        br.close()
    h.stop()


def tiny_png(w, h, rgb):
    import struct
    import zlib
    raw = b"".join(b"\0" + bytes(rgb) * w for _ in range(h))
    ch = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    return b"\x89PNG\r\n\x1a\n" + ch(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + ch(b"IDAT", zlib.compress(raw)) + ch(b"IEND", b"")


def wait_for(cond, timeout=5):
    end = time.time() + timeout
    while time.time() < end:
        if cond():
            return True
        time.sleep(0.05)
    return False


def api_apps(page):
    return page.evaluate("fetch('/api/apps').then(r=>r.json())")["apps"]


def test_no_remote_requests_and_no_js_errors(ui):
    page, h = ui
    for p in ("tong-quan", "thong-bao", "thoi-tiet", "man-cho", "thiet-bi", "cai-dat"):
        page.goto(page.url.split("#")[0] + "#" + p)
        page.wait_for_timeout(100)
    assert page.remote == [] and page.errors == []
    assert page.evaluate("document.fonts.check('15px BVP')")


def test_toggle_telegram_changes_api(ui):
    page, h = ui
    page.goto(page.url.split("#")[0] + "#thong-bao")
    assert next(a for a in api_apps(page) if a["name"] == "Telegram")["enabled"] is False
    sw = page.locator("input[aria-label='Gửi thông báo của Telegram lên dock']")
    sw.check(force=True)
    assert wait_for(lambda: next(a for a in api_apps(page) if a["name"] == "Telegram")["enabled"] is True)
    page.locator("li", has_text="Telegram").locator(".tog button", has_text="Im").click()
    assert wait_for(lambda: next(a for a in api_apps(page) if a["name"] == "Telegram")["sound"] is False)
    sw.uncheck(force=True)
    assert wait_for(lambda: next(a for a in api_apps(page) if a["name"] == "Telegram")["enabled"] is False)
    assert h.cfg.apps["Telegram"].sound is False


def test_add_app_by_name(ui):
    page, h = ui
    page.goto(page.url.split("#")[0] + "#thong-bao")
    page.click("#tb-add")
    page.fill("#tb-name", "Ghi chú nhanh")
    page.click("#tb-name-go")
    assert wait_for(lambda: any(a["name"] == "Ghi chú nhanh" and a["enabled"] and a["added_by_user"] for a in api_apps(page)))
    assert wait_for(lambda: page.locator("#tb-apps li", has_text="Ghi chú nhanh").count() == 1)


def test_send_test_notification(ui):
    page, h = ui
    page.goto(page.url.split("#")[0] + "#thong-bao")
    page.click("#t-send")
    assert wait_for(lambda: h.received("notify")), "dock gia khong nhan notify"
    assert wait_for(lambda: page.locator("#t-ok.on").count() == 1)


def test_wifi_password_field(ui):
    page, h = ui
    page.goto(page.url.split("#")[0] + "#cai-dat")
    page.click("#wf-scan")
    page.locator("#wf-list button", has_text="Ban_Cong").click()
    pw = page.locator("#wf-pw")
    assert pw.get_attribute("type") == "password"
    pw.fill("matkhau-that-12")
    page.click("#wf-go")
    assert wait_for(lambda: h.received("wifi_add"))
    sent = h.received("wifi_add")[0]
    assert sent["ssid"] == "Ban_Cong" and sent["pass"] == "matkhau-that-12"
    assert pw.input_value() == ""
    assert pw.get_attribute("type") == "password"
    assert "matkhau-that-12" not in page.content() and "matkhau-that-12" not in page.inner_text("#lg")


def test_wifi_short_password_not_sent(ui):
    page, h = ui
    page.goto(page.url.split("#")[0] + "#cai-dat")
    page.click("#wf-scan")
    page.locator("#wf-list button", has_text="Ban_Cong").click()
    page.fill("#wf-pw", "ngan")
    page.click("#wf-go")
    assert page.locator("#wf-msg.err").count() == 1
    assert h.received("wifi_add") == []


def test_display_settings_reach_dock(ui):
    page, h = ui
    page.goto(page.url.split("#")[0] + "#cai-dat")
    page.locator("#hz-theme button", has_text="Hoàng hôn").click()
    assert wait_for(lambda: any(d.get("theme") == 2 for d in h.received("set")))
    page.select_option("#hz-clk", "1")
    assert wait_for(lambda: any(d.get("clock") == 1 for d in h.received("set")))
    page.select_option("#hz-off", "-1.5")
    assert wait_for(lambda: any(d.get("tempOffset") == -1.5 for d in h.received("set")))


def test_dock_gone_shows_banner_and_locks(ui):
    page, h = ui
    page.goto(page.url.split("#")[0] + "#thong-bao")
    assert page.locator("#lost").is_hidden()
    h.close_dock()
    page.wait_for_selector("#lost:visible", timeout=8000)
    assert "Mất kết nối dock" in page.inner_text("#lost") and "đang thử lại" in page.inner_text("#lost")
    assert page.locator("#t-send").is_disabled()
    page.goto(page.url.split("#")[0] + "#cai-dat")
    assert page.locator("#wf-scan").is_disabled() and page.locator("#hz-clk").is_disabled()
    assert page.locator("#hz-theme button").first.is_disabled()


def test_weather_search_dalat(ui):
    page, h = ui
    page.goto(page.url.split("#")[0] + "#thoi-tiet")
    page.fill("#w-q", "Đà Lạt")
    page.locator("#w-res button", has_text="Đà Lạt").wait_for()
    assert "language=vi" in h.geo_queries[-1] and "count=8" in h.geo_queries[-1]
    page.locator("#w-res button", has_text="Đà Lạt").click()
    assert wait_for(lambda: any(d.get("city") == "Đà Lạt" for d in h.received("set")))
    s = next(d for d in h.received("set") if d.get("city") == "Đà Lạt")
    assert abs(s["lat"] - 11.9404) < 1e-6 and abs(s["lon"] - 108.4583) < 1e-6
    page.wait_for_selector("#w-name:has-text('Đà Lạt')")


def test_bg_upload_and_choice_persist(ui, tmp_path):
    page, h = ui
    page.goto(page.url.split("#")[0] + "#cai-dat")
    f = tmp_path / "a.png"
    f.write_bytes(tiny_png(320, 200, (90, 120, 80)))
    page.set_input_files("#bg-file", str(f))
    assert wait_for(lambda: h.cfg.bg.mode == "image" and (tmp_path / "bg" / "user.png").is_file())
    page.locator("#bg-list button", has_text="Núi và hồ").click()
    assert wait_for(lambda: h.cfg.bg.mode == "theme" and h.cfg.bg.preset == "mist-lake")
    bad = tmp_path / "x.png"
    bad.write_bytes(b"<svg></svg>" * 10)
    page.set_input_files("#bg-file", str(bad))
    page.wait_for_selector("#bg-msg:visible")


# ---------------------------------------------------------------- man cho
def man_cho(page):
    page.goto(page.url.split("#")[0] + "#man-cho")
    page.wait_for_selector("#mc-list li")
    return page


def pick(page, data, name="anh.png"):
    page.set_input_files("#mc-file", files=[{"name": name, "mimeType": "image/png", "buffer": data}])


def test_idle_empty_and_memory_bar(ui):
    page, h = ui
    man_cho(page)
    assert "Chưa có ảnh nào" in page.inner_text("#mc-list")
    assert "Còn 1,4 MB trên 1,4 MB" in page.inner_text("#mc-free")
    assert page.locator("#mc-sync").is_disabled()


def test_idle_drop_preview_send_progress_list(ui):
    from uiharness import demo_png, noisy_png
    page, h = ui
    h.dock.img_delay = 0.06
    man_cho(page)
    pick(page, noisy_png(), "Hoàng hôn Đà Lạt.png")
    page.wait_for_selector("#mc-img:not([hidden])")
    assert page.evaluate("[document.getElementById('mc-img').naturalWidth, document.getElementById('mc-img').naturalHeight]") == [160, 128]
    assert page.evaluate("getComputedStyle(document.getElementById('mc-img')).imageRendering") == "pixelated"
    assert page.evaluate("document.getElementById('mc-img').getBoundingClientRect().width") == 320
    assert "Hoàng hôn Đà Lạt, 400×200" in page.inner_text("#mc-cname")
    page.click("#mc-sync")
    page.wait_for_selector("#mc-list [role=progressbar]")
    assert page.locator("#mc-sync").is_disabled() and "Đang gửi" in page.inner_text("#mc-sync")
    page.wait_for_selector("#mc-list li:has-text('Hoàng hôn Đà Lạt') >> text=Ảnh tĩnh", timeout=20000)
    assert page.locator("#mc-list [role=progressbar]").count() == 0
    assert h.dock.img_items[0]["name"] == "Hoàng hôn Đà Lạt"
    assert "Đã gửi ảnh lên dock" in page.inner_text("#mc-msg")
    assert "Còn " in page.inner_text("#mc-free") and page.evaluate("parseFloat(document.getElementById('mc-bar').style.width)") > 1
    assert page.errors == []


def test_idle_reorder_delete_confirm(ui):
    from uiharness import demo_png
    page, h = ui
    man_cho(page)
    for n in ("Một", "Hai"):
        pick(page, demo_png(200, 160), n + ".png")
        page.wait_for_selector("#mc-img:not([hidden])")
        page.click("#mc-sync")
        page.wait_for_selector("#mc-list li:has-text('%s') >> text=Ảnh tĩnh" % n, timeout=20000)
    assert [x["name"] for x in h.dock.img_items] == ["Một", "Hai"]
    assert page.locator("#mc-list li").first.inner_text().startswith("Một")
    page.locator("#mc-list li", has_text="Hai").get_by_role("button", name="Lên").click()
    assert wait_for(lambda: [x["name"] for x in h.dock.img_items] == ["Hai", "Một"])
    page.wait_for_function("() => document.querySelector('#mc-list li').innerText.startsWith('Hai')")
    page.locator("#mc-list li", has_text="Hai").get_by_role("button", name="Xóa").click()
    assert len(h.dock.img_items) == 2                      # chua xoa: con hoi lai
    page.get_by_role("button", name="Hủy").click()
    assert len(h.dock.img_items) == 2 and page.get_by_role("button", name="Xóa thật").count() == 0
    page.locator("#mc-list li", has_text="Hai").get_by_role("button", name="Xóa").click()
    page.get_by_role("button", name="Xóa thật").click()
    assert wait_for(lambda: [x["name"] for x in h.dock.img_items] == ["Một"])
    page.wait_for_function("() => document.querySelectorAll('#mc-list li').length === 1")


def test_idle_drag_crop_changes_sent_region(ui):
    from retro import rv
    from uiharness import demo_png
    page, h = ui
    man_cho(page)
    pick(page, demo_png(600, 200, split=((255, 0, 0), (0, 0, 255))))
    page.wait_for_selector("#mc-img:not([hidden])")
    box = page.locator("#mc-win").bounding_box()
    page.mouse.move(box["x"] + box["width"] / 2, box["y"] + box["height"] / 2)
    page.mouse.down()
    page.mouse.move(box["x"] + box["width"] / 2 + 900, box["y"] + box["height"] / 2, steps=5)
    page.mouse.up()
    page.wait_for_timeout(300)
    page.click("#mc-sync")
    assert wait_for(lambda: h.dock.img_items, 20)
    frame = rv.decode(h.dock.img_items[0]["data"])[0][0]
    assert frame[:2] == b"\x1f\x00" and frame[-2:] == b"\x1f\x00"       # ca khung la xanh duong
    # phong to thu nho khung cat: thanh truot doi kich thuoc khung
    w0 = page.locator("#mc-win").bounding_box()["width"]
    page.locator("#mc-zoom").fill("200")
    page.wait_for_function("() => document.getElementById('mc-win').getBoundingClientRect().width < %f" % (w0 * 0.6))


def test_idle_clock_position_and_errors(ui):
    from uiharness import demo_png
    page, h = ui
    man_cho(page)
    page.get_by_role("button", name="Ẩn").click()
    assert wait_for(lambda: h.dock.cfg["idleClock"] == 2)
    page.wait_for_function("() => getComputedStyle(document.getElementById('mc-clk')).display === 'none'")
    page.get_by_role("button", name="Giữa", exact=True).click()
    assert wait_for(lambda: h.dock.cfg["idleClock"] == 1)
    page.wait_for_function("() => document.getElementById('mc-clk').classList.contains('c')")
    page.get_by_role("button", name="Trên trái").click()
    assert wait_for(lambda: h.dock.cfg["idleClock"] == 4)
    page.wait_for_function("() => document.getElementById('mc-clk').classList.contains('tl')")
    # anh trang: chu gio xem truoc doi sang den (cung quy tac voi dock)
    import io
    from PIL import Image
    buf = io.BytesIO(); Image.new("RGB", (200, 160), "white").save(buf, "PNG")
    pick(page, buf.getvalue(), "trang.png")
    page.wait_for_function("() => document.getElementById('mc-clk').classList.contains('lt')")
    # tat han man cho: idleSec 0, o thoi gian bi khoa; bat lai dung gia tri trong o
    page.locator("#mc-on").uncheck()
    assert wait_for(lambda: h.dock.cfg["idleSec"] == 0)
    page.wait_for_function("() => document.getElementById('mc-idle').disabled")
    page.locator("#mc-on").check()
    assert wait_for(lambda: h.dock.cfg["idleSec"] == 60)
    page.locator("#mc-idle").select_option("300")
    assert wait_for(lambda: h.dock.cfg["idleSec"] == 300)
    # khong phai anh
    pick(page, b"khong phai anh", "x.png")
    page.wait_for_selector("#mc-msg:has-text('Không đọc được ảnh')")
    # dock het cho
    h.dock.img_no_space = True
    pick(page, demo_png(200, 160), "y.png")
    page.wait_for_selector("#mc-img:not([hidden])")
    page.click("#mc-sync")
    page.wait_for_selector("#mc-msg:has-text('Dock hết chỗ chứa ảnh')")
    assert not page.locator("#mc-sync").is_disabled() and h.dock.img_items == []
    assert page.errors == []


def test_idle_screenshot(ui):
    from uiharness import demo_png
    page, h = ui
    man_cho(page)
    for n, seed in (("Rừng sương sớm", 3), ("Hồ nước Đà Lạt", 7), ("Hoàng hôn trên biển", 11)):
        pick(page, demo_png(800, 500, seed), n + ".png")
        page.wait_for_selector("#mc-img:not([hidden])")
        page.wait_for_timeout(300)
        page.click("#mc-sync")
        page.wait_for_selector("#mc-list li:has-text('%s') >> text=Ảnh tĩnh" % n, timeout=20000)
    pick(page, demo_png(800, 500, 21), "Sương mù buổi sớm.png")
    page.wait_for_selector("#mc-img:not([hidden])")
    page.wait_for_timeout(500)
    import pathlib
    out = pathlib.Path(__file__).parent / "out"
    out.mkdir(exist_ok=True)
    page.screenshot(path=str(out / "5-man-cho.png"))
