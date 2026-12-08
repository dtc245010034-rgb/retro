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
    """Dang nhap that: doi ?t= lay cookie (ma chi dung duoc mot lan)."""
    s = aiohttp.ClientSession(cookie_jar=aiohttp.CookieJar(unsafe=True))
    async with s.get(base + "/?t=" + TOKEN, allow_redirects=False) as r:
        assert r.status == 302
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
            assert c.value and c.value != TOKEN and c["httponly"] and c["samesite"].lower() == "strict"
        async with s.get(base + "/?t=" + TOKEN, allow_redirects=False) as r:  # dung lai: bi tu choi
            assert r.status == 403
        async with s.get(base + "/api/status") as r:  # cookie jar giu cookie
            assert r.headers["Cache-Control"] == "no-store"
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


async def test_cookie_value_is_token_rejected(srv):
    base = srv[0]
    async with aiohttp.ClientSession(cookie_jar=aiohttp.CookieJar(unsafe=True)) as s:
        s.cookie_jar.update_cookies({COOKIE: TOKEN}, aiohttp.client.URL(base))
        async with s.get(base + "/api/status") as r:
            assert r.status == 403


async def test_spoofed_host_403(srv):
    base, port = srv[0], srv[1]
    s = await authed_session(base)
    async with s:
        for h in ("evil.example", f"evil.example:{port}", f"127.0.0.1:{port + 1}"):
            async with s.get(base + "/api/status", headers={"Host": h}) as r:
                assert r.status == 403, h
            async with s.get(base + "/api/status", headers={"Host": h, "Origin": "http://" + h}) as r:
                assert r.status == 403, h
        with pytest.raises(aiohttp.WSServerHandshakeError):
            await s.ws_connect(base + "/ws", headers={"Host": f"evil.example:{port}",
                                                      "Origin": f"http://evil.example:{port}"})
        # localhost:PORT hop le
        async with s.get(base + "/api/status", headers={"Host": f"localhost:{port}"}) as r:
            assert r.status == 200
        async with s.get(base + "/api/status", headers={"Origin": f"http://localhost:{port}"}) as r:
            assert r.status == 200


async def test_set_whitelist_and_no_timeout_injection(srv):
    base, _, dock, _, _ = srv
    s = await authed_session(base)
    async with s:
        for body in ({"timeout": 1e9}, {"cmd": "wifi_forget"}, {"id": 5}, {"theme": 1, "evil": 1}, {"city": ["x"]}):
            async with s.post(base + "/api/dock/set", json=body) as r:
                assert r.status == 400, body
        assert not any(d["cmd"] == "set" for d in dock.received)
        async with s.post(base + "/api/dock/set", json={"theme": 2, "brightness": 100, "city": "Hà Nội"}) as r:
            assert r.status == 200
        got = [d for d in dock.received if d["cmd"] == "set"][0]
        assert got["theme"] == 2 and got["city"] == "Hà Nội"


async def test_outbound_limits_400(srv):
    base, _, dock, _, _ = srv
    s = await authed_session(base)
    async with s:
        bad = [("/api/wifi/add", {"ssid": "", "pass": ""}),
               ("/api/wifi/add", {"ssid": "a" * 33, "pass": ""}),
               ("/api/wifi/add", {"ssid": "ok", "pass": "short"}),
               ("/api/wifi/add", {"ssid": "ok", "pass": "p" * 64}),
               ("/api/wifi/add", {"ssid": "ok", "pass": 12345678}),
               ("/api/wifi/forget", {"ssid": "a" * 33}),
               ("/api/dock/set", {"city": "x" * 2500})]
        for path, b in bad:
            async with s.post(base + path, json=b) as r:
                assert r.status == 400, (path, str(b)[:30])
        assert not any(d["cmd"] in ("wifi_add", "wifi_forget", "set") for d in dock.received)
        for b in ({"ssid": "ok", "pass": ""}, {"ssid": "a" * 32, "pass": "p" * 63}, {"ssid": "ok", "pass": "p" * 8}):
            async with s.post(base + "/api/wifi/add", json=b) as r:
                assert r.status == 200


async def test_cmd_timeout_status_keeps_link(srv):
    base, _, dock, link, _ = srv
    dock.hang_on = "wifi_list"
    s = await authed_session(base)
    async with s:
        async with s.get(base + "/api/wifi/list") as r:
            assert r.status == 504
        assert link.connected


async def test_shutdown_closes_ws(srv):
    base, _, _, _, runner = srv
    s = await authed_session(base)
    async with s:
        ws = await s.ws_connect(base + "/ws")
        await ws.receive_json()
        await asyncio.wait_for(runner.cleanup(), 5)
        m = await asyncio.wait_for(ws.receive(), 2)
        assert m.type in (aiohttp.WSMsgType.CLOSE, aiohttp.WSMsgType.CLOSING, aiohttp.WSMsgType.CLOSED)



async def test_set_rejects_nan_and_lone_surrogate(srv):
    base, _, dock, _, _ = srv
    s = await authed_session(base)
    hdr = {"Content-Type": "application/json"}
    async with s:
        for raw in ('{"tempOffset": NaN}', '{"lat": Infinity}', '{"city": "\\ud800"}'):
            async with s.post(base + "/api/dock/set", data=raw, headers=hdr) as r:
                assert r.status == 400, raw
        async with s.post(base + "/api/wifi/add", data='{"ssid": "\\ud800", "pass": ""}', headers=hdr) as r:
            assert r.status == 400
        assert not any(d["cmd"] in ("set", "wifi_add") for d in dock.received)


async def test_apps_api(srv):
    base = srv[0]
    s = await authed_session(base)
    async with s:
        async with s.post(base + "/api/apps/add", json={"name": "Zalo"}) as r:
            assert r.status == 200
        async with s.get(base + "/api/apps") as r:
            a = (await r.json())["apps"]
        assert a == [{"name": "Zalo", "enabled": True, "sound": True, "added_by_user": True, "seen": False}]
        async with s.post(base + "/api/apps", json={"name": "zalo", "enabled": False, "sound": False}) as r:
            assert r.status == 200
        async with s.post(base + "/api/apps", json={"name": "nope", "enabled": False, "sound": False}) as r:
            assert r.status == 400
        async with s.get(base + "/api/apps/installed") as r:
            assert r.status == 200 and "apps" in await r.json()
        async with s.delete(base + "/api/apps/Zalo") as r:
            assert r.status == 200
        async with s.get(base + "/api/apps") as r:
            assert (await r.json())["apps"] == []
        async with s.post(base + "/api/notify/test") as r:
            assert r.status == 400  # khong co sender trong fixture


# ---- Task 14: anh nen, geocoding, tinh ----
PNG = b"\x89PNG\r\n\x1a\n" + b"\0" * 64
JPG = b"\xff\xd8\xff\xe0" + b"\0" * 64
WEBP = b"RIFF\x40\0\0\0WEBPVP8 " + b"\0" * 64


async def test_static_needs_cookie_and_serves_fonts(srv):
    base = srv[0]
    async with aiohttp.ClientSession() as s:
        async with s.get(base + "/static/app.css") as r:
            assert r.status == 403
    s = await authed_session(base)
    async with s:
        for path, ctype in (("/", "text/html"), ("/static/app.css", "text/css"), ("/static/app.js", "javascript"),
                            ("/static/fonts/BeVietnamPro-Regular.woff2", "font"), ("/static/bg/mist-lake.jpg", "image/jpeg")):
            async with s.get(base + path) as r:
                assert r.status == 200 and ctype in r.headers["Content-Type"], path
        async with s.get(base + "/static/../retro/web.py") as r:
            assert r.status in (403, 404)


async def test_bg_get_set(srv, tmp_path):
    base = srv[0]
    s = await authed_session(base)
    async with s:
        async with s.get(base + "/api/bg") as r:
            assert await r.json() == {"mode": "theme", "preset": "forest-mist", "color": "#d9d3bd", "alpha": 69, "image": False}
        async with s.post(base + "/api/bg", json={"mode": "color", "color": "#2C3A2A", "alpha": 80}) as r:
            d = await r.json()
            assert r.status == 200 and d["mode"] == "color" and d["color"] == "#2c3a2a" and d["alpha"] == 80
        for bad in ({"mode": "image"}, {"mode": "x"}, {"preset": "../../etc"}, {"color": "red"}, {"alpha": 10},
                    {"alpha": True}, {"alpha": "70"}, {"path": "x"}):
            async with s.post(base + "/api/bg", json=bad) as r:
                assert r.status == 400, bad
    assert Config.load(tmp_path / "c.json").bg.alpha == 80  # da ghi ra file cau hinh


async def test_bg_upload(srv, tmp_path):
    base = srv[0]
    s = await authed_session(base)
    async with s:
        for body in (b"GIF89a" + b"\0" * 64, b"<svg xmlns='x'></svg>" * 5, b"", PNG[:8]):
            async with s.post(base + "/api/bg/upload", data=body, headers={"Content-Type": "image/png"}) as r:
                assert r.status == 400, body[:8]
        async with s.post(base + "/api/bg/upload", data=b"\xff\xd8\xff" + b"\0" * (8 * 1024 * 1024)) as r:
            assert r.status == 413
        for body, kind in ((JPG, "jpg"), (PNG, "png"), (WEBP, "webp")):
            async with s.post(base + "/api/bg/upload", data=body, headers={"Content-Type": "text/plain"}) as r:  # tin byte dau, khong tin header
                d = await r.json()
                assert r.status == 200 and d["mode"] == "image" and d["image"] is True
            async with s.get(base + "/api/bg/image") as r:
                assert r.status == 200 and r.headers["Content-Type"] == {"jpg": "image/jpeg", "png": "image/png", "webp": "image/webp"}[kind]
                assert r.headers["X-Content-Type-Options"] == "nosniff" and await r.read() == body
        assert sorted(p.name for p in (tmp_path / "bg").iterdir()) == ["user.webp"]  # ban cu bi don
        async with s.post(base + "/api/bg", json={"mode": "image"}) as r:
            assert r.status == 200
    cfg = Config.load(tmp_path / "c.json")
    assert cfg.bg.mode == "image" and cfg.bg.path == "user.webp"


async def test_geo_proxy(srv, monkeypatch):
    from retro import web as W
    seen = []

    async def fake(url):
        seen.append(url)
        return {"results": [
            {"name": "Đà Lạt", "latitude": 11.9404, "longitude": 108.4583, "admin1": "Lâm Đồng", "country": "Việt Nam", "timezone": "Asia/Ho_Chi_Minh"},
            {"name": "hỏng", "latitude": "x"}, {"name": "ngoài", "latitude": 99, "longitude": 1}]}
    monkeypatch.setattr(W, "_geo_fetch", fake)
    base = srv[0]
    s = await authed_session(base)
    async with s:
        async with s.get(base + "/api/geo", params={"q": "Đà Lạt"}) as r:
            d = await r.json()
        assert r.status == 200 and [x["name"] for x in d["results"]] == ["Đà Lạt"] and d["results"][0]["lat"] == 11.9404
        assert seen[0].startswith("https://geocoding-api.open-meteo.com/v1/search?")
        assert "language=vi" in seen[0] and "count=8" in seen[0] and "name=%C4%90%C3%A0+L%E1%BA%A1t" in seen[0]
        for q in ("", "   ", "x" * 65, "a\nb"):
            async with s.get(base + "/api/geo", params={"q": q}) as r:
                assert r.status == 400
        async def boom(url):
            raise OSError("mang")
        monkeypatch.setattr(W, "_geo_fetch", boom)
        async with s.get(base + "/api/geo", params={"q": "x"}) as r:
            assert r.status == 502
