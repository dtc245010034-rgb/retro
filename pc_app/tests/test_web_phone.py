"""Test trang dien thoai (web/) bang Playwright Chromium, giu 'navigator.bluetooth' gia lap dock bang JS.
Khong co Playwright/Chromium thi bo qua."""
import functools
import http.server
import struct
import threading
import zlib
from pathlib import Path

import pytest

try:
    from playwright.sync_api import sync_playwright
except ImportError:  # pragma: no cover
    sync_playwright = None

pytestmark = pytest.mark.skipif(sync_playwright is None, reason="chua cai playwright (pip install playwright)")

WEB = Path(__file__).resolve().parents[2] / "web"
OUT = Path(__file__).resolve().parent / "out"

FAKE = r"""
(() => {
  const SVC = '7e1a0001-5c3b-4e6a-9a59-2f1c0d0e0a01', RX = '7e1a0002-5c3b-4e6a-9a59-2f1c0d0e0a01', TX = '7e1a0003-5c3b-4e6a-9a59-2f1c0d0e0a01';
  const F = window.__fake = {
    items: [], next: 1, total: 4 * 1024 * 1024, up: null, cmds: [], bigPkts: 0, inProgress: 0, inProgressSeen: 0,
    tooLong: 0, dup: true, busy: false, dieAfterChunks: null, chunks: 0, requests: 0, order: [], dev: null, connected: false,
  };
  const enc = new TextEncoder(), dec = new TextDecoder();
  function crc32(b) { let c = ~0 >>> 0; for (const x of b) { c ^= x; for (let k = 0; k < 8; k++) c = (c >>> 1) ^ (0xEDB88320 & -(c & 1)); } return ~c >>> 0; }
  let acc = '';
  const txListeners = [];
  let txChain = Promise.resolve();
  let seed = 12345;
  const rnd = n => { seed = (seed * 1103515245 + 12345) & 0x7fffffff; return seed % n; };
  F.lines = 0;
  // Tra loi chia o ranh gioi byte ngau nhien (ke ca giua ky tu UTF-8), doi khi them mot dong su kien khong id
  // vao cung goi, va mot ban sao muon cua moi tra loi (nhu tra loi cu den sau khi lenh het gio).
  function notify(obj, late) {
    let text = JSON.stringify(obj) + '\n';
    if (!late && rnd(3) === 0) text = JSON.stringify({ ev: 'x' }) + '\n' + text;
    const bytes = enc.encode(text);
    let o = 0;
    const pieces = [];
    while (o < bytes.length) { const n = Math.min(244, 1 + rnd(120)); pieces.push(bytes.slice(o, o + n)); o += n; }
    // Thong bao den dung thu tu (nhu BLE that): moi tra loi xep sau tra loi truoc, cac manh cach nhau 1 ms
    pieces.forEach(part => {
      txChain = txChain.then(() => new Promise(res => setTimeout(() => { if (F.connected) for (const l of txListeners) l({ target: { value: new DataView(part.buffer) } }); res(); }, 1)));
    });
    if (!late && F.dup) setTimeout(() => notify(obj, true), 8 + pieces.length);
  }
  function err(i, e, extra) { return Object.assign({ id: i, ok: false, err: e }, extra || {}); }
  function handle(d) {
    const i = d.id, c = d.cmd;
    F.cmds.push(d);
    if (['img_begin', 'img_chunk', 'img_end', 'img_abort'].includes(c) && F.busy) return err(i, 'busy');
    if (c === 'hello') return { id: i, ok: true, fw: '0.7' };
    if (c === 'img_list') return { id: i, ok: true, total: F.total, used: F.items.reduce((a, x) => a + x.data.length, 0), items: F.items.map(x => ({ file: x.file, name: x.name, size: x.data.length, frames: x.frames })) };
    if (c === 'img_begin') { F.up = { name: d.name, size: d.size, crc: d.crc, buf: [] }; F.have = 0; return { id: i, ok: true }; }
    if (c === 'img_chunk') {
      if (!F.up) return err(i, 'no upload');
      if (d.off !== F.have) return err(i, 'offset', { have: F.have });
      const raw = Uint8Array.from(atob(d.data), ch => ch.charCodeAt(0));
      if (raw.length > 1024) return err(i, 'too big');
      F.up.buf.push(raw); F.have += raw.length; F.chunks++;
      if (F.dieAfterChunks !== null && F.chunks >= F.dieAfterChunks) { setTimeout(() => F.disconnect(), 0); return null; }
      return { id: i, ok: true, have: F.have };
    }
    if (c === 'img_end') {
      const u = F.up; if (!u) return err(i, 'no upload'); F.up = null;
      const all = new Uint8Array(F.have); let o = 0; for (const p of u.buf) { all.set(p, o); o += p.length; }
      if (all.length !== u.size) return err(i, 'size');
      if (crc32(all) !== u.crc) return err(i, 'crc');
      const frames = all[0] === 82 ? all[8] | (all[9] << 8) : 1;
      const k = F.next++; F.items.push({ file: k, name: u.name, data: all, frames }); F.last = all;
      return { id: i, ok: true, file: k };
    }
    if (c === 'img_abort') { F.up = null; return { id: i, ok: true }; }
    if (c === 'img_del') { const n = F.items.length; F.items = F.items.filter(x => x.file !== d.file); return F.items.length < n ? { id: i, ok: true } : err(i, 'no file'); }
    if (c === 'img_order') {
      const cur = Object.fromEntries(F.items.map(x => [x.file, x]));
      if (!Array.isArray(d.files) || [...d.files].sort().join() !== Object.keys(cur).map(Number).sort().join()) return err(i, 'order');
      F.items = d.files.map(f => cur[f]); F.order.push(d.files); return { id: i, ok: true };
    }
    return err(i, 'not allowed');
  }
  const rx = {
    async writeValueWithoutResponse(dv) {
      if (!F.connected) throw new DOMException('GATT Server is disconnected.', 'NetworkError');
      if (F.inProgress > 0) { F.inProgress--; F.inProgressSeen++; throw new DOMException('GATT operation already in progress.', 'NetworkError'); }
      const u8 = dv instanceof Uint8Array ? dv : new Uint8Array(dv.buffer || dv);
      if (u8.length > 244) { F.bigPkts++; throw new DOMException('Value can not exceed 244 bytes', 'InvalidModificationError'); }
      acc += dec.decode(u8, { stream: true });
      let k;
      while ((k = acc.indexOf('\n')) >= 0) {
        const line = acc.slice(0, k); acc = acc.slice(k + 1);
        if (enc.encode(line).length > 2048) { F.tooLong++; notify({ ok: false, err: 'too long' }); continue; }
        const r = handle(JSON.parse(line));
        if (r) notify(r);
      }
    },
  };
  const tx = {
    addEventListener(t, fn) { if (t === 'characteristicvaluechanged') txListeners.push(fn); },
    removeEventListener(t, fn) { const i = txListeners.indexOf(fn); if (i >= 0) txListeners.splice(i, 1); },
    async startNotifications() { return tx; },
  };
  const svc = { async getCharacteristic(u) { if (u === RX) return rx; if (u === TX) return tx; throw new Error('no char'); } };
  const listeners = [];
  const dev = {
    name: 'Retro',
    gatt: {
      get connected() { return F.connected; },
      async connect() { F.connected = true; return { async getPrimaryService(u) { if (u !== SVC) throw new Error('no svc'); return svc; } }; },
      disconnect() { F.disconnect(); },
    },
    addEventListener(t, fn) { if (t === 'gattserverdisconnected') listeners.push(fn); },
    removeEventListener(t, fn) { const i = listeners.indexOf(fn); if (i >= 0) listeners.splice(i, 1); },
  };
  F.disconnect = () => { if (!F.connected) return; F.connected = false; acc = ''; for (const l of [...listeners]) l({}); };
  navigator.bluetooth = { async requestDevice(o) {
    F.requests++; F.lastRequest = JSON.stringify(o);
    return dev;
  } };
})();
"""


def png(w, h):
    raw = b"".join(b"\0" + b"".join(bytes(((x * 255 // w), (y * 255 // h), ((x + y) * 255 // (w + h)))) for x in range(w)) for y in range(h))
    ch = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    return b"\x89PNG\r\n\x1a\n" + ch(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + ch(b"IDAT", zlib.compress(raw)) + ch(b"IEND", b"")


@pytest.fixture(scope="module")
def site():
    class Q(http.server.SimpleHTTPRequestHandler):
        def log_message(self, *a):
            pass
    srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Q, directory=str(WEB)))
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    yield "http://127.0.0.1:%d/" % srv.server_address[1]
    srv.shutdown()


@pytest.fixture(scope="module")
def browser():
    with sync_playwright() as p:
        try:
            br = p.chromium.launch()
        except Exception as e:
            pytest.skip("khong mo duoc Chromium cua Playwright: %s" % str(e).splitlines()[0])
        yield br
        br.close()


def open_page(browser, site, fake=True, vp=None):
    ctx = browser.new_context(viewport=vp or {"width": 390, "height": 900}, locale="vi-VN", has_touch=True)
    page = ctx.new_page()
    page.errors = []
    page.on("pageerror", lambda e: page.errors.append(str(e)))
    if fake:
        page.add_init_script(FAKE)
    page.goto(site)
    return page


@pytest.fixture
def page(browser, site):
    pg = open_page(browser, site)
    yield pg
    pg.context.close()


def connect(page):
    page.click("#connect")
    page.wait_for_selector("#connect:has-text('Đã nối dock')")


def pick(page, data, name="anh.png", mime="image/png"):
    page.set_input_files("#file", files=[{"name": name, "mimeType": mime, "buffer": data}])
    page.wait_for_selector("#crop:not([hidden])")
    page.wait_for_function("document.querySelector('#prev').getContext('2d').getImageData(80,64,1,1).data[3] > 0")


def test_connect_lists_images_and_requests_retro_filter(page):
    page.evaluate("__fake.items.push({file: 7, name: 'Ảnh đẹp lắm ' + 'ệ'.repeat(30), data: new Uint8Array(2048), frames: 1}); __fake.next = 8")
    connect(page)
    assert page.locator("#list li b").all_inner_texts() == ["Ảnh đẹp lắm " + "ệ" * 30]
    assert '"name":"Retro"' in page.evaluate("__fake.lastRequest")
    assert "7e1a0001-5c3b-4e6a-9a59-2f1c0d0e0a01" in page.evaluate("__fake.lastRequest")
    assert page.evaluate("__fake.cmds.map(c => c.cmd)")[:2] == ["hello", "img_list"]
    assert page.locator("#pick").is_enabled()
    assert not page.errors


def test_upload_png_matches_convert_and_shows_progress(page):
    connect(page)
    pick(page, png(320, 256))
    assert page.locator("#send").is_enabled()
    page.locator("#send").click()
    page.wait_for_selector("#smsg:has-text('Đã gửi xong')")
    assert page.evaluate("document.querySelector('#bar').style.width") == "100%"
    assert page.locator("#list li b").all_inner_texts() == ["anh"]
    assert page.evaluate("__fake.bigPkts") == 0 and page.evaluate("__fake.tooLong") == 0
    got = page.evaluate("Array.from(__fake.last)")
    same = page.evaluate("""async (bytes) => {
      const m = await import('/js/conv.js');
      const src = await m.load(new File([new Uint8Array(bytes)], 'x.png', {type: 'image/png'}));
      const d = await m.convert(src, [0, 0, 320, 256]);
      return Array.from(d);
    }""", list(png(320, 256)))
    assert got[:4] == [82, 86, 49, 0]
    assert got == same
    cmds = page.evaluate("__fake.cmds.map(c => c.cmd)")
    assert cmds.count("img_begin") == 1 and cmds.count("img_end") == 1 and cmds.count("img_chunk") == -(-len(got) // 1024)
    OUT.mkdir(exist_ok=True)
    page.screenshot(path=str(OUT / "6-trang-dien-thoai.png"), full_page=True)
    assert not page.errors


def test_busy_on_begin_reports_pc_upload(page):
    connect(page)
    page.evaluate("__fake.busy = true")
    pick(page, png(160, 128))
    page.locator("#send").click()
    page.wait_for_selector("#smsg:has-text('Dock đang nhận ảnh từ máy tính')")
    assert page.locator("#send").is_enabled()
    assert page.evaluate("__fake.items.length") == 0


def test_disconnect_mid_send_reenables_connect(page):
    connect(page)
    pick(page, png(320, 256))
    page.evaluate("__fake.dieAfterChunks = 2")
    page.locator("#send").click()
    page.wait_for_selector("#status:has-text('Mất kết nối')")
    page.wait_for_selector("#smsg:has-text('Mất kết nối dock')")
    assert page.locator("#connect").is_enabled()
    assert page.locator("#send").is_disabled()
    assert page.evaluate("__fake.items.length") == 0
    # nối lại được
    page.evaluate("__fake.dieAfterChunks = null")
    connect(page)
    assert page.locator("#send").is_enabled()


def test_gatt_in_progress_is_retried(page):
    connect(page)
    page.evaluate("__fake.inProgress = 3")
    pick(page, png(160, 128))
    page.evaluate("__fake.inProgress = 3")
    page.locator("#send").click()
    page.wait_for_selector("#smsg:has-text('Đã gửi xong')")
    assert page.evaluate("__fake.inProgressSeen") == 3
    assert page.evaluate("__fake.items.length") == 1


def test_delete_and_reorder_send_exact_commands(page):
    page.evaluate("""__fake.items.push({file: 3, name: 'A', data: new Uint8Array(100), frames: 1}, {file: 5, name: 'B', data: new Uint8Array(100), frames: 1}, {file: 9, name: 'C', data: new Uint8Array(100), frames: 1})""")
    connect(page)
    page.wait_for_timeout(350)   # nut moi ve chi nhan sau 300 ms
    page.click("button[aria-label='Xuống, A']")
    page.wait_for_function("document.querySelectorAll('#list li b')[0].textContent === 'B'")
    assert page.evaluate("__fake.order") == [[5, 3, 9]]
    page.wait_for_timeout(350)
    page.click("button[aria-label='Lên, C']")
    page.wait_for_function("document.querySelectorAll('#list li b')[1].textContent === 'C'")
    assert page.evaluate("__fake.order")[-1] == [5, 9, 3]
    page.click("button[aria-label='Xóa B']")
    assert page.evaluate("__fake.cmds.filter(c => c.cmd === 'img_del').length") == 0   # moi bam 1 lan: chua xoa
    page.wait_for_timeout(350)
    page.click("button[aria-label='Xóa thật B']")
    page.wait_for_function("document.querySelectorAll('#list li').length === 2")
    dels = page.evaluate("__fake.cmds.filter(c => c.cmd === 'img_del')")
    assert [d["file"] for d in dels] == [5]
    assert page.locator("#list li b").all_inner_texts() == ["C", "A"]


def test_offset_error_resumes_from_have(page):
    connect(page)
    pick(page, png(320, 256))
    # lam dock mat khoi 2 mot lan: lan sau img_chunk thu 3 bi bao sai offset
    page.evaluate("""(() => { const F = __fake; const orig = F.cmds.push.bind(F.cmds); let hit = false;
      F.cmds.push = (d) => { if (d.cmd === 'img_chunk' && d.off === 2048 && !hit) { hit = true; F.up.buf.pop(); F.have -= 1024; } return orig(d); }; })()""")
    page.locator("#send").click()
    page.wait_for_selector("#smsg:has-text('Đã gửi xong')")
    assert page.evaluate("__fake.items.length") == 1
    offs = page.evaluate("__fake.cmds.filter(c => c.cmd === 'img_chunk').map(c => c.off)")
    assert offs.count(2048) == 2   # gui lai tu have do dock bao


def test_no_web_bluetooth_message(browser, site):
    pg = open_page(browser, site, fake=False)
    pg.evaluate("1")
    assert "Cần Chrome trên Android" in pg.locator("#status").inner_text()
    assert pg.locator("#connect").is_disabled()
    pg.context.close()


def test_manifest_and_no_spike_page():
    import json
    m = json.loads((WEB / "manifest.webmanifest").read_text(encoding="utf-8"))
    assert m["display"] == "standalone" and m["start_url"]
    assert not (WEB / "spike-ble.html").exists()


def test_delete_needs_confirmation_and_can_be_cancelled(page):
    page.evaluate("__fake.items.push({file: 3, name: 'A', data: new Uint8Array(100), frames: 1})")
    connect(page)
    page.click("button[aria-label='Xóa A']")
    page.click("button:has-text('Hủy')")
    assert page.locator("button[aria-label='Xóa A']").count() == 1
    page.wait_for_timeout(100)
    assert page.evaluate("__fake.cmds.filter(c => c.cmd === 'img_del').length") == 0
    assert page.locator("#list li b").all_inner_texts() == ["A"]


def test_pick_and_send_locked_while_sending(page):
    connect(page)
    pick(page, png(320, 256))
    locked = page.evaluate("(() => { document.querySelector('#send').click(); return [document.querySelector('#pick').disabled, document.querySelector('#send').disabled]; })()")
    assert locked == [True, True]
    page.wait_for_selector("#smsg:has-text('Đã gửi xong')")
    assert page.locator("#pick").is_enabled()


def test_double_tap_up_and_delete_send_one_command(page):
    page.evaluate("""__fake.items.push({file: 3, name: 'A', data: new Uint8Array(100), frames: 1}, {file: 5, name: 'B', data: new Uint8Array(100), frames: 1}, {file: 9, name: 'C', data: new Uint8Array(100), frames: 1})""")
    connect(page)
    page.wait_for_timeout(350)
    # cham doi Lên: chi mot img_order, lan cham thu hai (nut o cung cho tren danh sach vua doi) bi bo
    page.locator("button[aria-label='Lên, C']").dblclick(delay=20)
    page.wait_for_function("document.querySelectorAll('#list li b')[1].textContent === 'C'")
    page.wait_for_timeout(500)
    assert page.evaluate("__fake.order") == [[3, 9, 5]]
    assert not page.evaluate("document.querySelector('#smsg').classList.contains('bad')") or page.locator("#smsg").inner_text() == ""
    page.wait_for_timeout(350)
    # cham doi Xóa: lan hai roi vao 'Xóa thật?' o cung cho, khong duoc xoa ngay
    page.locator("button[aria-label='Xóa A']").dblclick(delay=20)
    page.wait_for_timeout(500)
    assert page.evaluate("__fake.cmds.filter(c => c.cmd === 'img_del').length") == 0
    assert page.locator("button[aria-label='Xóa thật A']").count() == 1
    page.locator("button[aria-label='Xóa thật A']").dblclick(delay=20)
    page.wait_for_function("document.querySelectorAll('#list li').length === 2")
    page.wait_for_timeout(500)
    assert [d["file"] for d in page.evaluate("__fake.cmds.filter(c => c.cmd === 'img_del')")] == [3]
