"""Chup 4 man (Tong quan, Thong bao, Thoi tiet, Cai dat) o 1280x800 voi dock gia -> tests/out/*.png (gitignored).
Chay: .venv/bin/python tests/shots.py"""
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
sys.path.insert(0, str(Path(__file__).parent.parent))
from playwright.sync_api import sync_playwright  # noqa: E402
from uiharness import Harness  # noqa: E402

OUT = Path(__file__).parent / "out"


def main():
    OUT.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory() as d:
        h = Harness(Path(d))
        url = h.start()
        with sync_playwright() as p:
            br = p.chromium.launch()
            pg = br.new_context(viewport={"width": 1280, "height": 800}, locale="vi-VN").new_page()
            pg.goto(url)
            pg.wait_for_selector("#side-foot b:has-text('Dock đã nối')")
            base = url.split("?")[0]
            h.dock.event({"evt": "hello", "device": "retro", "fw": "0.5"})
            h.dock.event({"evt": "wifi", "state": "connected", "reason": 0})
            pg.goto(base + "#tong-quan"); pg.wait_for_timeout(600)
            pg.screenshot(path=str(OUT / "1-tong-quan.png"))
            pg.goto(base + "#thong-bao"); pg.click("#tb-add"); pg.wait_for_timeout(500)
            pg.screenshot(path=str(OUT / "2-thong-bao.png"))
            pg.goto(base + "#thoi-tiet"); pg.fill("#w-q", "Đà"); pg.locator("#w-res button").first.wait_for(); pg.wait_for_timeout(300)
            pg.screenshot(path=str(OUT / "3-thoi-tiet.png"))
            pg.goto(base + "#cai-dat"); pg.click("#wf-scan"); pg.locator("#wf-list button", has_text="Ban_Cong").wait_for()
            pg.locator("#wf-list button", has_text="Ban_Cong").click(); pg.wait_for_timeout(300)
            pg.screenshot(path=str(OUT / "4-cai-dat.png"))
            br.close()
        h.stop()
    print("\n".join(str(f) for f in sorted(OUT.glob("*.png"))))


if __name__ == "__main__":
    main()
