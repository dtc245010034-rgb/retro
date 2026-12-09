"""Test kho anh tren board that (Task 17): lenh img_*. Chay (tu thu muc goc repo):
    pc_app/.venv/bin/python -m pytest tests/device/test_img.py -v
Can: dock cam USB, da nap firmware/retro moi (build.sh); dong Retro PC app truoc (no giu cong).
Test chi xoa nhung anh do chinh no gui len. Anh 1 MiB la nhieu khung nhieu ngau nhien (khong nen duoc).
"""
import base64
import os
import struct
import sys
import time
import zlib

import pytest

from conftest import needs_reset

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "..", "pc_app"))
from retro import rv  # noqa: E402

CHUNK = 1024
MAX_SECONDS = 40.0
RESERVE = 16384


def make_big(frames=25, seed=1):
    """RV1 ~1 MiB (nho hon 1048576): `frames` khung nhieu ngau nhien 160x128."""
    import random
    rnd = random.Random(seed)
    fr = [(rnd.randbytes(rv.FRAME_BYTES), 100) for _ in range(frames)]
    data = rv.encode(fr)
    assert len(data) <= 1 << 20
    return data


def make_small(color=0x1234):
    """RV1 mot khung don sac, ~1 KB."""
    return rv.encode([(struct.pack("<H", color) * rv.NPIX, 0)])


def crc(data):
    return zlib.crc32(data) & 0xFFFFFFFF


def begin(dock, name, data, crc_delta=0):
    return dock.cmd("img_begin", name=name, size=len(data), crc=(crc(data) + crc_delta) & 0xFFFFFFFF)


def send_chunks(dock, data, start=0, stop=None):
    stop = len(data) if stop is None else stop
    for off in range(start, stop, CHUNK):
        r = dock.cmd("img_chunk", off=off, data=base64.b64encode(data[off:min(off + CHUNK, stop)]).decode(), timeout=5.0)
        assert r["ok"] is True, r
        assert r["have"] == min(off + CHUNK, stop)


def upload(dock, name, data, crc_delta=0):
    """Gui tron mot file. Tra ve (tra loi cua img_end, giay)."""
    t0 = time.time()
    r = begin(dock, name, data, crc_delta)
    assert r["ok"] is True, r
    send_chunks(dock, data)
    r = dock.cmd("img_end", timeout=15.0)
    return r, time.time() - t0


def img_list(dock):
    # Sau reset, kho anh mount sau "hello" vai vong lap: cho het "no fs".
    deadline = time.time() + 10.0
    r = dock.cmd("img_list", timeout=5.0)
    while r.get("err") == "no fs" and time.time() < deadline:
        time.sleep(0.2)
        r = dock.cmd("img_list", timeout=5.0)
    assert r["ok"] is True, r
    return r


@pytest.fixture
def mine(dock):
    """Danh sach file do test tao; don het sau moi test."""
    dock.cmd("img_abort")
    files = []
    yield files
    dock.cmd("img_abort")
    have = {i["file"] for i in img_list(dock)["items"]}
    for f in files:
        if f in have:
            dock.cmd("img_del", file=f)


def test_upload_1mib(dock, mine):
    before = img_list(dock)
    data = make_big()
    r, secs = upload(dock, "Nhiễu thử", data)
    assert r["ok"] is True, r
    mine.append(r["file"])
    print("\nupload %d byte: %.1f s (%.1f KiB/s); total=%d used %d -> " % (len(data), secs, len(data) / 1024 / secs, before["total"], before["used"]), end="")
    assert secs <= MAX_SECONDS
    after = img_list(dock)
    print("%d, trong ~%d" % (after["used"], after["total"] - after["used"] - RESERVE))
    assert [i for i in after["items"] if i["file"] == r["file"]] == [dict(file=r["file"], name="Nhiễu thử", size=len(data), frames=25)]
    assert len(after["items"]) == len(before["items"]) + 1
    assert after["used"] >= before["used"] + len(data)


@needs_reset
def test_abort_midway_and_reset(dock, mine):
    before = img_list(dock)
    data = make_big()
    assert begin(dock, "dở", data)["ok"] is True
    send_chunks(dock, data, 0, len(data) // 2)
    dock.reset()  # mo lai cong / khoi dong lai: file tam bi don
    after = img_list(dock)
    assert after["items"] == before["items"]
    assert after["used"] <= before["used"] + 4096
    r = dock.cmd("img_chunk", off=0, data="AAAA")
    assert r["ok"] is False and r["err"] == "no upload"


def test_bad_crc(dock, mine):
    before = img_list(dock)
    data = make_small()
    r, _ = upload(dock, "sai crc", data, crc_delta=1)
    assert r["ok"] is False and r["err"] == "crc"
    assert img_list(dock)["items"] == before["items"]
    # sai dinh dang (dung crc): format
    junk = bytes(range(256)) * 4
    r, _ = upload(dock, "rác", junk)
    assert r["ok"] is False and r["err"] == "format"
    assert img_list(dock)["items"] == before["items"]
    # sai offset
    assert begin(dock, "off", data)["ok"] is True
    r = dock.cmd("img_chunk", off=10, data="AAAA")
    assert r["ok"] is False and r["err"] == "offset" and r["have"] == 0
    assert dock.cmd("img_abort")["ok"] is True


@needs_reset
def test_order_del_survive_reset(dock, mine):
    base = [i["file"] for i in img_list(dock)["items"]]
    ids = []
    for k, name in enumerate(["một", "hai", "ba"]):
        r, _ = upload(dock, name, make_small(0x100 * (k + 1)))
        assert r["ok"] is True, r
        ids.append(r["file"])
        mine.append(r["file"])
    a, b, c = ids
    assert dock.cmd("img_order", files=base + [c, a, b])["ok"] is True
    assert [i["file"] for i in img_list(dock)["items"]] == base + [c, a, b]
    assert dock.cmd("img_order", files=[c, a])["err"] == "order"
    assert dock.cmd("img_order", files=base + [c, c, b])["err"] == "order"
    assert dock.cmd("img_del", file=a)["ok"] is True
    assert dock.cmd("img_del", file=a)["err"] == "no file"
    dock.reset()
    lst = img_list(dock)["items"]
    assert [i["file"] for i in lst] == base + [c, b]
    assert [i["name"] for i in lst][len(base):] == ["ba", "hai"]
    assert all(i["frames"] == 1 for i in lst[len(base):])


@needs_reset
def test_fill_until_full_then_clear(dock, mine):
    before = img_list(dock)
    big = make_big()
    stop = None
    n = 0
    for n in range(1, 40):
        data = big if n <= 12 else make_small(n)
        r = begin(dock, "đầy %d" % n, data)
        if not r["ok"]:
            stop = r["err"]
            break
        send_chunks(dock, data)
        r = dock.cmd("img_end", timeout=15.0)
        assert r["ok"] is True, r
        mine.append(r["file"])
    print("\nday sau %d lan, loi = %s, used = %d / %d" % (n, stop, img_list(dock)["used"], before["total"]))
    assert stop in ("no space", "full")
    for f in mine:
        assert dock.cmd("img_del", file=f)["ok"] is True
    mine.clear()
    after = img_list(dock)
    assert after["items"] == before["items"]
    assert abs(after["used"] - before["used"]) <= 8192
    dock.reset()
    assert img_list(dock)["items"] == before["items"]
