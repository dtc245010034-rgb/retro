#!/usr/bin/env python3
"""Kiem tra giao dien app Linux, theo cach cua mockup/verify.py (do tuong phan tren diem anh da ve).

  .venv/bin/python tests/verify_ui.py

  1. Tuong phan chu >= WCAG AA tren moi anh nen co san (va mau tron sang/toi), o do mo kinh thap nhat cho phep va o mac dinh, moi man.
  2. Khong co border-radius ngoai 10/6/3 px (tru cong tac, giu nguyen nhu mockup): tinh theo CSS/JS/HTML va do tren DOM that.
  3. Khong tai font hay tai nguyen tu mang; font nam trong static/fonts va that su duoc nap.
  4. Khong emoji; moi ky tu hien ra deu co glyph trong Be Vietnam Pro.
Thoat 1 neu co loi. Can playwright + chromium (python -m playwright install chromium), pillow, numpy."""
import io
import re
import sys
import tempfile
import time
import types
import unicodedata
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
STATIC = ROOT / "retro" / "static"
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(ROOT))

# dung lai bo do chu cua mockup/verify.py; no import 'cdp' (websocket-client) ma ta khong can
sys.modules.setdefault("cdp", types.SimpleNamespace(Chrome=None))
sys.path.insert(0, str(ROOT.parent / "mockup"))
sys.dont_write_bytecode = True
from verify import APP_TEXT_JS, HIDE_TEXT_JS, SHOW_TEXT_JS, CONTRAST_MIN, CONTRAST_MIN_LARGE, _lum  # noqa: E402

PAGES = ["tong-quan", "thong-bao", "thoi-tiet", "man-cho", "thiet-bi", "cai-dat"]
RADIUS_OK = {"10px", "6px", "3px", "0", "0px", "var(--r1)", "var(--r2)", "var(--r3)", "0 var(--r3) var(--r3) 0"}
EMOJI = re.compile("[\U0001F000-\U0001FFFF☀-➿⬀-⯿️‍⃣]")


# ---------------------------------------------------------------- 2, 3, 4: tinh
def static_check() -> int:
    bad = 0
    css = (STATIC / "app.css").read_text(encoding="utf-8")
    html = (STATIC / "index.html").read_text(encoding="utf-8")
    js = (STATIC / "app.js").read_text(encoding="utf-8")
    # ---- border-radius: moi gia tri phai thuoc 10/6/3 (qua bien --r1..3); cong tac (.sw) giu nguyen nhu mockup
    n = 0
    for sel, val in re.findall(r"([^{}]+)\{[^{}]*?border-radius:\s*([^;}]+)", css):
        n += 1
        if ".sw" in sel:
            continue
        if val.strip() not in RADIUS_OK:
            bad += 1
            print("LỖI border-radius %r ở %r" % (val.strip(), sel.strip()[:50]))
    for name, txt in (("index.html", html), ("app.js", js)):
        for val in re.findall(r"border-radius:\s*([^;\"'`}]+)", txt):
            n += 1
            if val.strip() not in RADIUS_OK:
                bad += 1
                print("LỖI border-radius %r trong %s" % (val.strip(), name))
    for v in ("--r1", "--r2", "--r3"):
        m = re.search(v + r":\s*(\d+)px", css)
        if not m or m.group(1) != {"--r1": "10", "--r2": "6", "--r3": "3"}[v]:
            bad += 1
            print("LỖI biến %s không phải 10/6/3 px" % v)
    print("  %s %d khai báo border-radius, đều là 10/6/3 px (trừ công tắc)" % ("ok  " if not bad else "LỖI", n))
    # ---- font va tai nguyen: khong URL tuyet doi, khong @import, khong CDN
    b0 = bad
    for name, txt in (("app.css", css), ("index.html", html), ("app.js", js)):
        t = txt.replace("http://www.w3.org/2000/svg", "").replace("ws://${location.host}", "")  # khai bao XML va WebSocket cung nguon
        for m in re.findall(r"(?:https?:)?//[A-Za-z0-9.-]+\.[a-z]{2,}[^\s\"')]*|wss?://\S+|@import", t):
            if name == "app.js" and m.startswith("//"):  # chu thich // trong JS co cham, vd "// Giao dien."
                continue
            bad += 1
            print("LỖI tham chiếu ra mạng trong %s: %s" % (name, m))
    faces = re.findall(r"@font-face\{[^}]*src:url\(([^)]+)\)", css)
    if len(faces) != 4:
        bad += 1
        print("LỖI cần đúng 4 @font-face (400/500/600/700), có %d" % len(faces))
    for f in faces:
        if f.startswith(("http", "/", "data:")) or not (STATIC / f).is_file():
            bad += 1
            print("LỖI font không nằm trong static: %s" % f)
    print("  %s font chỉ tải từ static/fonts (%d @font-face), không tải gì từ mạng" % ("ok  " if bad == b0 else "LỖI", len(faces)))
    # ---- emoji trong ma nguon
    b0 = bad
    for name, txt in (("app.css", css), ("index.html", html), ("app.js", js)):
        for m in EMOJI.finditer(txt):
            bad += 1
            print("LỖI emoji U+%04X trong %s" % (ord(m.group()), name))
        if not unicodedata.is_normalized("NFC", txt):
            bad += 1
            print("LỖI %s không ở dạng NFC" % name)
    print("  %s không emoji, chữ ở dạng NFC trong CSS/HTML/JS" % ("ok  " if bad == b0 else "LỖI"))
    return bad


# ---------------------------------------------------------------- 1, 2, 3, 4: tren trang that
def contrast_page(page, tag):
    import numpy as np
    from PIL import Image
    sh = page.evaluate("document.getElementById('main').scrollHeight")
    ch = page.evaluate("document.getElementById('main').clientHeight")
    seen, bad, worst, n, top = set(), 0, (99, ""), 0, 0
    while True:
        page.evaluate("document.getElementById('main').scrollTop=%d" % top)
        page.wait_for_timeout(180)
        items = page.evaluate(APP_TEXT_JS)
        page.evaluate(HIDE_TEXT_JS)
        page.wait_for_timeout(60)
        im = np.asarray(Image.open(io.BytesIO(page.screenshot())).convert("RGB")).astype(float)
        page.evaluate(SHOW_TEXT_JS)
        for it in items:
            key = (it["t"], round(it["x"]), round(it["ay"]))
            if key in seen:
                continue
            seen.add(key)
            x0, x1 = max(0, int(it["x"])), min(im.shape[1], int(it["x"] + it["w"]) + 1)
            y0, y1 = max(0, int(it["y"])), min(im.shape[0], int(it["y"] + it["h"]) + 1)
            if x1 <= x0 or y1 <= y0:
                continue
            bg = im[y0:y1, x0:x1].reshape(-1, 3)
            r, g, b, al = it["c"]
            a = al * it["o"]
            fg = a * np.array([r, g, b]) + (1 - a) * bg
            L1, L2 = _lum(fg), _lum(bg)
            ratio = (np.maximum(L1, L2) + .05) / (np.minimum(L1, L2) + .05)
            m = float(ratio.min())
            n += 1
            need = CONTRAST_MIN_LARGE if (it["fs"] >= 24 or (it["fs"] >= 18.66 and it["fw"] >= 700)) else CONTRAST_MIN
            if m < worst[0]:
                worst = (m, it["t"])
            if m < need:
                bad += 1
                print("LỖI [%s] tương phản %.2f < %.1f: “%s” (%gpx w%d)" % (tag, m, need, it["t"], it["fs"], it["fw"]))
        if top + ch >= sh - 1:
            break
        top += max(200, ch - 140)
    page.evaluate("document.getElementById('main').scrollTop=0")
    return bad, worst[0], n


def prepare(page, pg):
    """Mo cac phan an de do ca chu trong do: hop Them app, ket qua tim khu vuc, mang Wi-Fi da chon."""
    if pg == "thong-bao":
        if page.locator("#tb-addp").is_hidden():
            page.click("#tb-add")
        page.wait_for_selector("#tb-inst button")
    elif pg == "thoi-tiet":
        if not page.locator("#w-res button").count():
            page.fill("#w-q", "Đà")
            page.locator("#w-res button").first.wait_for()
    elif pg == "man-cho":
        from uiharness import demo_png
        if not page.locator("#mc-list button").count():
            page.set_input_files("#mc-file", files=[{"name": "Rừng sương sớm.png", "mimeType": "image/png", "buffer": demo_png(800, 500, 3)}])
            page.wait_for_selector("#mc-img:not([hidden])")
            page.click("#mc-sync")
            page.wait_for_selector("#mc-list button")
        if page.locator("#mc-img[hidden]").count():
            page.set_input_files("#mc-file", files=[{"name": "Hồ nước.png", "mimeType": "image/png", "buffer": demo_png(800, 500, 7)}])
            page.wait_for_selector("#mc-img:not([hidden])")
    elif pg == "cai-dat":
        if not page.locator("#wf-list button", has_text="Ban_Cong").count():
            page.click("#wf-scan")
            page.locator("#wf-list button", has_text="Ban_Cong").wait_for()
        page.locator("#wf-list button", has_text="Ban_Cong").click()


def browser_check() -> int:
    from playwright.sync_api import sync_playwright
    from fontTools.ttLib import TTFont
    from uiharness import Harness
    bad = 0
    with tempfile.TemporaryDirectory() as d:
        h = Harness(Path(d))
        url = h.start()
        base = url.split("?")[0]
        try:
            with sync_playwright() as p:
                br = p.chromium.launch()
                page = br.new_context(viewport={"width": 1280, "height": 800}, locale="vi-VN").new_page()
                remote, errors = [], []
                page.on("request", lambda r: remote.append(r.url) if not r.url.startswith(("http://127.0.0.1", "data:", "blob:")) else None)
                page.on("pageerror", lambda e: errors.append(str(e)))
                page.goto(url)
                page.wait_for_selector("#side-foot b:has-text('Dock đã nối')")
                chars = set()
                stats = []
                cases = [("Rừng sương", "{mode:'theme',preset:'forest-mist'}"), ("Núi và hồ", "{mode:'theme',preset:'mist-lake'}"),
                         ("Sườn núi", "{mode:'theme',preset:'mist-slope'}"), ("màu trơn sáng", "{mode:'color',color:'#d9d3bd'}"),
                         ("màu trơn tối", "{mode:'color',color:'#2c3a2a'}")]
                for name, js in cases:
                    for a in (69, 0):  # mac dinh va thap nhat (RetroBg.set ep len muc thap nhat tinh duoc cho nen nay)
                        for pg in PAGES:
                            page.goto(base + "#" + pg)
                            prepare(page, pg)
                            page.evaluate("RetroBg.set(Object.assign(%s,{a:%d}))" % (js, a))
                            page.wait_for_timeout(350)
                            val = page.evaluate("+document.getElementById('bg-a').value")
                            mn = page.evaluate("RetroBg.min()")
                            if val < mn or page.evaluate("+document.getElementById('bg-a').min") != mn:
                                bad += 1
                                print("LỖI [%s] thanh trượt %s, mức thấp nhất tính được %s" % (name, val, mn))
                            b, lo, k = contrast_page(page, "nền %s, mờ %d%%, %s" % (name, val, pg))
                            bad += b
                            stats.append((lo, k))
                            chars |= set(page.evaluate("document.querySelector('.page.on').innerText + document.querySelector('aside').innerText"))
                    print("  nền %-14s: mức mờ thấp nhất %d%%, đã đo ở mặc định và mức thấp nhất, %d màn" % (name, page.evaluate("RetroBg.min()"), len(PAGES)))
                print("Tương phản: %d dòng chữ ở %d lượt, thấp nhất %.2f (AA: 4,5 chữ thường, 3 chữ lớn)" % (sum(k for _, k in stats), len(stats), min(lo for lo, _ in stats)))
                # ---- bo goc do tren DOM that (tru cong tac)
                for pg in PAGES:
                    page.goto(base + "#" + pg)
                    prepare(page, pg)
                    r = page.evaluate("""[...document.querySelectorAll('body *')].filter(e=>!e.closest('.sw')&&!e.matches('.bg,.bg *,svg,svg *,input[type=range]')).map(e=>{const c=getComputedStyle(e);return [e.className||e.tagName,[c.borderTopLeftRadius,c.borderTopRightRadius,c.borderBottomLeftRadius,c.borderBottomRightRadius]]}).filter(([n,rs])=>rs.some(v=>!['0px','10px','6px','3px'].includes(v)))""")
                    for n, rs in r[:5]:
                        bad += 1
                        print("LỖI [%s] bán kính ngoài 10/6/3: %s %s" % (pg, n, rs))
                print("  %s bán kính trên DOM thật: chỉ 10/6/3 px (trừ công tắc)" % ("ok  " if not bad else "LỖI"))
                # ---- font da nap, khong tai gi tu mang
                fonts = page.evaluate("[...document.fonts].filter(f=>f.status==='loaded').map(f=>f.family+' '+f.weight)")
                ok = len(fonts) >= 3 and not remote
                print("  %s font nạp từ static (%s), yêu cầu ra ngoài 127.0.0.1: %s" % ("ok  " if ok else "LỖI", ", ".join(sorted(fonts)), remote or "không"))
                bad += (not ok)
                if errors:
                    bad += 1
                    print("LỖI JS:", errors)
                # ---- glyph va emoji trong chu hien ra
                cmaps = [TTFont(str(STATIC / "fonts" / ("BeVietnamPro-%s.woff2" % w))).getBestCmap() for w in ("Regular", "Medium", "SemiBold", "Bold")]
                miss = [c for c in chars if c not in " \n\t " and not all(ord(c) in cm for cm in cmaps)]
                emo = [c for c in chars if EMOJI.match(c)]
                for c in miss:
                    bad += 1
                    print("LỖI ký tự U+%04X %r không có trong Be Vietnam Pro" % (ord(c), c))
                for c in emo:
                    bad += 1
                    print("LỖI emoji U+%04X trong chữ hiển thị" % ord(c))
                print("  %s %d ký tự khác nhau trên mọi màn, đều có glyph, không emoji" % ("ok  " if not miss and not emo else "LỖI", len(chars)))
                br.close()
        finally:
            h.stop()
    return bad


def main() -> int:
    bad = static_check()
    bad += browser_check()
    print("KẾT QUẢ: %s" % ("ĐẠT" if not bad else "%d lỗi" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
