"""Cac route /api/idle/* (man cho): qua guard, gioi han 20 MB, toi da 3 anh nguon, mot lan gui, ws tien do."""
import asyncio
import io
import os

import aiohttp
import pytest
from PIL import Image

from retro.config import Config
from retro.link import Link
from retro.web import make_app, start_server
from fakedock import FakeDock
from test_web import TOKEN, authed_session


def png(w=300, h=200, c=(200, 30, 30)):
    b = io.BytesIO()
    Image.new("RGB", (w, h), c).save(b, "PNG")
    return b.getvalue()


@pytest.fixture
async def srv(tmp_path):
    dock = FakeDock(boot_delay=0.1, rich=True)
    link = Link(lambda: dock.path)
    task = asyncio.create_task(link.run())
    for _ in range(250):
        if link.connected:
            break
        await asyncio.sleep(0.02)
    assert link.connected
    runner, port = await start_server(make_app(link, Config.load(tmp_path / "c.json"), TOKEN))
    yield f"http://127.0.0.1:{port}", dock
    await runner.cleanup()
    task.cancel()
    try:
        await task
    except asyncio.CancelledError:
        pass
    dock.close()


def form(data, name="a.png"):
    f = aiohttp.FormData()
    f.add_field("file", data, filename=name, content_type="image/png")
    return f


async def upload(s, base, data=None, name="a.png"):
    async with s.post(base + "/api/idle/src", data=form(data or png(), name)) as r:
        return r.status, await r.json()


async def test_guard_on_every_route(srv):
    base, _ = srv
    calls = [("POST", "/api/idle/src"), ("POST", "/api/idle/preview"), ("POST", "/api/idle/send"),
             ("GET", "/api/idle/list"), ("POST", "/api/idle/order"), ("DELETE", "/api/idle/3")]
    async with aiohttp.ClientSession() as s:
        for m, p in calls:
            async with s.request(m, base + p) as r:
                assert r.status == 403, p
    async with await authed_session(base) as s:
        for m, p in calls:
            async with s.request(m, base + p, headers={"Origin": "http://evil.example"}) as r:
                assert r.status == 403, p
            async with s.request(m, base + p, headers={"Host": "evil.example"}) as r:
                assert r.status == 403, p


async def test_upload_preview_send_list_order_delete(srv):
    base, dock = srv
    async with await authed_session(base) as s:
        async with s.ws_connect(base + "/ws", headers={"Origin": base}) as ws:
            st, d = await upload(s, base)
            assert st == 200 and (d["w"], d["h"], d["frames"]) == (300, 200, 1)
            crop = [0, 0, 250, 200]
            async with s.post(base + "/api/idle/preview", json={"id": d["id"], "crop": crop}) as r:
                assert r.status == 200 and r.content_type == "image/png"
                assert Image.open(io.BytesIO(await r.read())).size == (160, 128)
            for name in ("Hoàng hôn", "Mèo"):
                async with s.post(base + "/api/idle/send", json={"id": d["id"], "crop": crop, "name": name}) as r:
                    assert r.status == 200
                evs = []
                while True:
                    m = await asyncio.wait_for(ws.receive_json(), 20)
                    if m.get("type", "").startswith("img_"):
                        evs.append(m)
                        if m["type"] in ("img_done", "img_error"):
                            break
                assert evs[-1]["type"] == "img_done", evs[-1]
                pcts = [e["pct"] for e in evs if e["type"] == "img_progress"]
                assert pcts == sorted(pcts) and pcts[-1] == 100
            assert [x["name"] for x in dock.img_items] == ["Hoàng hôn", "Mèo"]
        async with s.get(base + "/api/idle/list") as r:
            d = await r.json()
            assert [x["name"] for x in d["items"]] == ["Hoàng hôn", "Mèo"] and d["total"] > d["used"] > 0
        a, b = (x["file"] for x in d["items"])
        async with s.post(base + "/api/idle/order", json={"files": [b, a]}) as r:
            assert r.status == 200
        async with s.post(base + "/api/idle/order", json={"files": [b]}) as r:
            assert r.status == 400
        async with s.delete(base + f"/api/idle/{b}") as r:
            assert r.status == 200
        async with s.delete(base + f"/api/idle/{b}") as r:
            assert r.status == 400 and (await r.json())["msg"] == "Ảnh không còn trên dock"
        async with s.delete(base + "/api/idle/abc") as r:
            assert r.status == 400


async def test_upload_limits_and_bad_files(srv):
    base, _ = srv
    async with await authed_session(base) as s:
        st, d = await upload(s, base, b"khong phai anh")
        assert st == 400 and d["msg"] == "Không đọc được ảnh"
        st, d = await upload(s, base, os.urandom(21 * 1024 * 1024))
        assert st == 413
        async with s.post(base + "/api/idle/src", data=b"raw") as r:
            assert r.status == 400
        ids = []
        for i in range(4):
            st, d = await upload(s, base, png(20 + i, 20))
            assert st == 200
            ids.append(d["id"])
        async with s.post(base + "/api/idle/preview", json={"id": ids[0], "crop": [0, 0, 20, 16]}) as r:
            assert r.status == 404
        async with s.post(base + "/api/idle/preview", json={"id": ids[3], "crop": [0, 0, 23, 18]}) as r:
            assert r.status == 200
        async with s.post(base + "/api/idle/preview", json={"id": ids[3], "crop": "x"}) as r:
            assert r.status == 400


async def test_one_send_at_a_time_and_errors(srv):
    base, dock = srv
    dock.img_no_space = True
    async with await authed_session(base) as s:
        async with s.ws_connect(base + "/ws", headers={"Origin": base}) as ws:
            _, d = await upload(s, base)
            body = {"id": d["id"], "crop": [0, 0, 250, 200], "name": "x"}
            async with s.post(base + "/api/idle/send", json=body) as r:
                assert r.status == 200
                async with s.post(base + "/api/idle/send", json=body) as r2:
                    assert r2.status == 409
                async with s.get(base + "/api/idle/list") as r3:
                    assert r3.status == 409
            while True:
                m = await asyncio.wait_for(ws.receive_json(), 20)
                if m.get("type") == "img_error":
                    assert m["msg"] == "Dock hết chỗ chứa ảnh"
                    break
        await asyncio.sleep(0.05)
        async with s.get(base + "/api/idle/list") as r:
            assert r.status == 200
        dock.img_nofs = True
        async with s.get(base + "/api/idle/list") as r:
            assert r.status == 200  # fake chi tu choi img_begin


async def test_idle_clock_through_dock_set(srv):
    base, dock = srv
    async with await authed_session(base) as s:
        async with s.post(base + "/api/dock/set", json={"idleClock": 2}) as r:
            assert r.status == 200
    assert dock.cfg["idleClock"] == 2


async def test_previews_never_run_in_parallel_and_newest_wins(srv, monkeypatch):
    import threading
    import time
    from retro import imgconv
    real = imgconv.preview_png
    state = {"now": 0, "max": 0, "calls": 0}
    lock = threading.Lock()

    def slow(src, crop):
        with lock:
            state["now"] += 1
            state["calls"] += 1
            state["max"] = max(state["max"], state["now"])
        time.sleep(0.15)
        try:
            return real(src, crop)
        finally:
            with lock:
                state["now"] -= 1
    monkeypatch.setattr(imgconv, "preview_png", slow)
    base, _ = srv
    async with await authed_session(base) as s:
        _, d = await upload(s, base)

        async def one(i):
            async with s.post(base + "/api/idle/preview", json={"id": d["id"], "crop": [i, 0, 100, 80]}) as r:
                return r.status
        st = await asyncio.gather(*(one(i) for i in range(8)))
        assert state["max"] == 1
        assert st[-1] == 200 and st.count(409) >= 1 and state["calls"] < 8


async def test_long_name_truncated_not_rejected(srv):
    base, dock = srv
    async with await authed_session(base) as s:
        _, d = await upload(s, base)
        async with s.post(base + "/api/idle/send", json={"id": d["id"], "crop": [0, 0, 250, 200], "name": "Â" * 400}) as r:
            assert r.status == 200
        for _ in range(200):
            if dock.img_items:
                break
            await asyncio.sleep(0.05)
        assert dock.img_items[0]["name"] == "Â" * 40
