import asyncio
import os
import time

import pytest

from retro import imgsend
from retro.imgsend import SendError
from fakedock import FakeDock


async def wait_for(pred, t=5.0):
    end = time.time() + t
    while time.time() < end:
        if pred():
            return
        await asyncio.sleep(0.02)
    raise AssertionError("het gio cho dieu kien")


@pytest.fixture
async def env():
    from retro.link import Link
    dock = FakeDock()
    link = Link(lambda: dock.path)
    task = asyncio.create_task(link.run())
    await wait_for(lambda: link.connected)
    yield dock, link
    task.cancel()
    try:
        await task
    except asyncio.CancelledError:
        pass
    dock.close()


def blob(n=5000):
    return b"RV1\0" + os.urandom(n)


async def test_send_all_with_progress(env):
    dock, link = env
    data, seen = blob(5000), []
    k = await imgsend.send(link, data, "Ảnh đẹp", seen.append)
    assert dock.img_items[0]["data"] == data and dock.img_items[0]["file"] == k
    assert dock.img_items[0]["name"] == "Ảnh đẹp"
    assert seen == sorted(seen) and seen[-1] == 100 and len(set(seen)) > 3 and max(seen[:-1]) <= 99
    chunks = [d for d in dock.received if d["cmd"] == "img_chunk"]
    assert len(chunks) == 5 and all(len(d["data"]) <= 1368 for d in chunks)
    assert [d["off"] for d in chunks] == [0, 1024, 2048, 3072, 4096]


async def test_offset_error_resends_from_have(env):
    dock, link = env
    dock.img_offset_once_at = 2048
    data = blob(5000)
    await imgsend.send(link, data, "x")
    assert dock.img_items[0]["data"] == data
    offs = [d["off"] for d in dock.received if d["cmd"] == "img_chunk"]
    assert offs == [0, 1024, 2048, 1024, 2048, 3072, 4096]


async def test_garbled_chunk_is_resent(env):
    dock, link = env
    dock.img_bad_once_at = 1024
    data = blob(3000)
    await imgsend.send(link, data, "x")
    assert dock.img_items[0]["data"] == data
    offs = [d["off"] for d in dock.received if d["cmd"] == "img_chunk"]
    assert offs == [0, 1024, 1024, 2048]


async def test_connection_lost_midway(env):
    dock, link = env
    dock.img_die_after_chunks = 2
    t = time.time()
    with pytest.raises(SendError) as e:
        await imgsend.send(link, blob(900_000), "x")
    assert str(e.value) == "Mất kết nối dock, ảnh cũ vẫn còn"
    assert time.time() - t < 10


async def test_no_space(env):
    dock, link = env
    dock.img_no_space = True
    with pytest.raises(SendError, match="Dock hết chỗ chứa ảnh"):
        await imgsend.send(link, blob(), "x")
    assert dock.img_items == [] and not [d for d in dock.received if d["cmd"] == "img_chunk"]


async def test_no_fs(env):
    dock, link = env
    dock.img_nofs = True
    with pytest.raises(SendError, match="Bộ nhớ ảnh của dock chưa sẵn sàng"):
        await imgsend.send(link, blob(), "x")


async def test_end_error_sends_abort(env):
    dock, link = env
    dock.img_check_format = True
    with pytest.raises(SendError):
        await imgsend.send(link, b"XXXX" + os.urandom(100), "x")
    assert dock.received[-1]["cmd"] == "img_abort"


async def test_end_timeout_reports_lost_and_aborts(env, monkeypatch):
    dock, link = env
    dock.img_hang_on_end = True
    monkeypatch.setattr(imgsend, "T_END", 0.3)
    with pytest.raises(SendError, match="Mất kết nối dock"):
        await imgsend.send(link, blob(), "x")
    assert dock.received[-1]["cmd"] == "img_abort"


def test_clean_name():
    f = imgsend.clean_name
    assert f("Hoàng hôn trên biển") == "Hoàng hôn trên biển"
    assert f("a" * 60) == "a" * 40
    assert f("cat 🐱 mèo") == "cat mèo"
    assert f("日本語") == "Ảnh"
    assert f("²③٣7") == "7"
    assert f("  x\x00\ny ") == "x y"
    import unicodedata
    assert unicodedata.is_normalized("NFC", f(unicodedata.normalize("NFD", "Đà Lạt")))


async def test_unexpected_exception_aborts_upload(env, monkeypatch):
    dock, link = env
    real = link.cmd
    n = {"c": 0}

    async def boom(cmd, timeout=3.0, **kw):
        if cmd == "img_chunk":
            n["c"] += 1
            if n["c"] == 2:
                raise RuntimeError("loi bat ngo")
        return await real(cmd, timeout, **kw)
    monkeypatch.setattr(link, "cmd", boom)
    with pytest.raises(RuntimeError):
        await imgsend.send(link, blob(5000), "x")
    assert dock.received[-1]["cmd"] == "img_abort"


async def test_cancel_aborts_upload(env):
    dock, link = env
    dock.img_delay = 0.2
    t = asyncio.create_task(imgsend.send(link, blob(20000), "x"))
    await wait_for(lambda: any(d["cmd"] == "img_chunk" for d in dock.received))
    t.cancel()
    with pytest.raises(asyncio.CancelledError):
        await t
    await wait_for(lambda: dock.received[-1]["cmd"] == "img_abort")
