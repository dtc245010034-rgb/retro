import asyncio
import logging

import aiohttp
import pytest

from retro.config import Config
from retro.link import Link
from retro.web import COOKIE, make_app, start_server
from fakedock import FakeDock

TOKEN = "tok" * 12


@pytest.fixture
async def srv(tmp_path):
    dock = FakeDock(boot_delay=0.1)
    link = Link(lambda: dock.path)
    task = asyncio.create_task(link.run())
    for _ in range(250):
        if link.connected:
            break
        await asyncio.sleep(0.02)
    assert link.connected
    app = make_app(link, Config.load(tmp_path / "c.json"), TOKEN)
    runner, port = await start_server(app)
    yield f"http://127.0.0.1:{port}", port, dock, link, runner
    await runner.cleanup()
    task.cancel()
    try:
        await task
    except asyncio.CancelledError:
        pass
    dock.close()


async def authed_session(base):
    s = aiohttp.ClientSession(cookie_jar=aiohttp.CookieJar(unsafe=True))
    s.cookie_jar.update_cookies({COOKIE: TOKEN}, aiohttp.client.URL(base))
    return s


async def test_no_cookie_403(srv):
    base = srv[0]
    async with aiohttp.ClientSession() as s:
        for path in ("/", "/api/status", "/ws"):
            async with s.get(base + path) as r:
                assert r.status == 403
        async with s.post(base + "/api/wifi/scan") as r:
            assert r.status == 403


async def test_token_exchange(srv):
    base = srv[0]
    async with aiohttp.ClientSession(cookie_jar=aiohttp.CookieJar(unsafe=True)) as s:
        async with s.get(base + "/?t=sai", allow_redirects=False) as r:
            assert r.status == 403
        async with s.get(base + "/?t=" + TOKEN, allow_redirects=False) as r:
            assert r.status == 302 and r.headers["Location"] == "/"
            c = r.cookies[COOKIE]
            assert c.value == TOKEN and c["httponly"] and c["samesite"].lower() == "strict"
        async with s.get(base + "/api/status") as r:  # cookie jar giu cookie
            assert r.status == 200
            d = await r.json()
            assert d["link"] is True and d["fw"] == "0.5"


async def test_ws_origin(srv):
    base, port = srv[0], srv[1]
    s = await authed_session(base)
    async with s:
        with pytest.raises(aiohttp.WSServerHandshakeError) as e:
            await s.ws_connect(base + "/ws", headers={"Origin": "http://evil.example"})
        assert e.value.status == 403
        async with s.ws_connect(base + "/ws", headers={"Origin": base}) as ws:
            m = await ws.receive_json()
            assert m == {"evt": "link", "up": True}
            srv[2].event({"evt": "wifi", "state": "up", "reason": 0})
            m = await asyncio.wait_for(ws.receive_json(), 2)
            assert m["evt"] == "wifi"


async def test_post_evil_origin_403(srv):
    base = srv[0]
    s = await authed_session(base)
    async with s:
        async with s.post(base + "/api/wifi/scan", headers={"Origin": "http://evil.example"}) as r:
            assert r.status == 403


async def test_wifi_password_not_logged(srv, caplog):
    base, _, dock, _, _ = srv
    caplog.set_level(logging.DEBUG)
    s = await authed_session(base)
    async with s:
        async with s.post(base + "/api/wifi/add", json={"ssid": "Nha", "pass": "matkhau123"}) as r:
            assert r.status == 200
    sent = [d for d in dock.received if d["cmd"] == "wifi_add"]
    assert sent and sent[0]["pass"] == "matkhau123"  # den dock duoc
    assert "matkhau123" not in caplog.text
    assert all("matkhau123" not in r.getMessage() for r in caplog.records)


async def test_dock_set_error_and_link_down(srv):
    base, _, dock, link, _ = srv
    s = await authed_session(base)
    async with s:
        async with s.post(base + "/api/dock/set", json={"theme": "bad"}) as r:
            assert r.status == 400 and (await r.json())["key"] == "theme"
        dock.close()
        for _ in range(100):
            if not link.connected:
                break
            await asyncio.sleep(0.02)
        async with s.get(base + "/api/status") as r:
            assert (await r.json()) == {"link": False}
        async with s.get(base + "/api/wifi/list") as r:
            assert r.status == 503


async def test_listens_loopback_only(srv):
    runner = srv[4]
    assert all(a[0] == "127.0.0.1" for a in runner.addresses)
