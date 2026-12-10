"""Test firmware 0.4.1 tren board that (Task 6, buoc 2). Chay: pytest -v tests/device/test_usb.py
Can: dock cam USB cong CH343, da nap firmware/retro (build.sh). Xem conftest.py cho RETRO_PORT/RETRO_BAUD.
Test tu doi do sang roi tra lai gia tri cu.
"""
import os
import time

import pathlib, re
FW = re.search(r'#define RETRO_FW "([^"]+)"', (pathlib.Path(__file__).resolve().parents[2] / "firmware/retro/src/proto.h").read_text()).group(1)

import pytest

from conftest import needs_reset

SAVE_WAIT = 3.0  # firmware luu cai dat sau 2 s khong doi


def test_hello(dock):
    r = dock.cmd("hello")
    assert r["ok"] is True and r["fw"] == FW and r["device"] == "retro"


@needs_reset
def test_reset_says_hello(dock):
    h = dock.reset()
    assert h["fw"] == FW
    assert dock.cmd("status")["ok"] is True


@needs_reset
def test_set_brightness_survives_reset(dock):
    before = dock.cmd("status")["cfg"]["brightness"]
    new = 77 if before != 77 else 133
    try:
        r = dock.cmd("set", brightness=new)
        assert r["ok"] is True and r["cfg"]["brightness"] == new
        time.sleep(SAVE_WAIT)
        dock.reset()
        assert dock.cmd("status")["cfg"]["brightness"] == new
    finally:
        dock.cmd("set", brightness=before)
        time.sleep(SAVE_WAIT)


def test_set_sanitizes(dock):
    before = dock.cmd("status")["cfg"]
    try:
        r = dock.cmd("set", brightness=100, tempOffset=11)
        assert r["ok"] is False and r["err"] == "bad value" and r["key"] == "tempOffset"
        r = dock.cmd("set", brightness=100, idleSec=7)
        assert r["ok"] is False and r["err"] == "bad value" and r["key"] == "idleSec"
        r = dock.cmd("set", brightness=100, theme="xanh")
        assert r["ok"] is False and r["err"] == "bad value" and r["key"] == "theme"
        assert dock.cmd("status")["cfg"] == before  # lenh hong khong doi gi
        r = dock.cmd("set", brightness=100, bogus=1)
        assert r["ok"] is False and r["err"] == "unknown key"
        assert dock.cmd("status")["cfg"] == before
    finally:
        dock.cmd("set", **before)
        time.sleep(SAVE_WAIT)


def test_bad_json(dock):
    dock.send_raw(b"{oops\n")
    r = dock.wait_json(lambda d: d.get("ok") is False)
    assert r["err"] == "bad json" and r["id"] is None
    assert dock.cmd("status")["ok"] is True


def test_unknown_cmd(dock):
    r = dock.cmd("format_flash")
    assert r["ok"] is False and r["err"] == "unknown cmd"


def test_long_line_does_not_hang(dock):
    dock.send_raw(b"x" * 5000 + b"\n")
    r = dock.wait_json(lambda d: d.get("ok") is False)
    assert r["err"] == "line too long"
    big = '{"cmd":"notify","app":"A","body":"' + "a" * 3000 + '"}\n'
    dock.send_raw(big.encode())
    assert dock.wait_json(lambda d: d.get("ok") is False)["err"] == "line too long"
    assert dock.cmd("status")["ok"] is True


def test_notify(dock):
    n0 = dock.cmd("status")["unread"]
    r = dock.cmd("notify", app="Thư điện tử", sender="Bạn Hoa", body="Tối nay họp nhóm lúc 8 giờ 🌿", beep=False)
    assert r["ok"] is True and r["unread"] == min(n0 + 1, 20)
    s = dock.cmd("status")
    assert s["page"] == "notify"


def test_status_shape_and_heap(dock):
    s = dock.cmd("status")
    for k in ("temp", "tempRaw", "hum", "page", "notes", "unread", "cfg", "heap", "minHeap", "maxBlock", "up", "uiUs", "drawUs", "saveErr"):
        assert k in s, k
    # DHT doc duoc thi la so, loi thi la null; khong bao gio la chuoi hay so gia
    assert s["temp"] is None or isinstance(s["temp"], (int, float))
    assert s["minHeap"] >= 40 * 1024, s
    print("\nheap %(heap)d min %(minHeap)d block %(maxBlock)d uiUs %(uiUs)d drawUs %(drawUs)d" % s)


def test_burst_of_commands(dock):
    # 200 lenh lien tiep khong doi tra loi: dock phai tra du 200, dung thu tu
    ids = list(range(5000, 5200))
    payload = "".join('{"id":%d,"cmd":"status"}\n' % i for i in ids).encode()
    dock.send_raw(payload)
    got = [dock.wait_json(lambda d: "id" in d, timeout=5.0)["id"] for _ in ids]
    assert got == ids


@pytest.mark.skipif(os.environ.get("RETRO_DHT_UNPLUGGED") != "1",
                    reason="rut day DATA cua DHT11 roi chay voi RETRO_DHT_UNPLUGGED=1")
def test_dht_unplugged_gives_null(dock):
    time.sleep(8)  # 3 lan doc loi lien tiep, moi lan 2 s
    s = dock.cmd("status")
    assert s["temp"] is None and s["hum"] is None
