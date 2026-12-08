import math
"""May chu web cuc bo: chi 127.0.0.1, moi yeu cau can cookie phien, WebSocket kiem Origin.
Khong log than yeu cau (mat khau Wi-Fi) va khong bat access log (URL dau tien mang token)."""
import asyncio
import hmac
import json
import logging
import secrets
import unicodedata
from pathlib import Path
from urllib.parse import urlsplit

from aiohttp import web

from .link import CmdTimeout, DockError, Link, LinkDown

log = logging.getLogger("retro.web")
COOKIE = "retro_session"
STATIC = Path(__file__).parent / "static"


SET_KEYS = {"brightness", "theme", "clock", "idleSec", "sound", "tempOffset", "wifi", "lat", "lon", "city"}



def _utf8_ok(s: str) -> bool:
    """False neu chuoi co surrogate le (tu JSON \\ud800), khong ma hoa UTF-8 duoc."""
    try:
        s.encode()
        return True
    except UnicodeEncodeError:
        return False

def _allowed_hosts(req: web.Request) -> set[str]:
    sock = req.transport.get_extra_info("sockname") if req.transport else None
    if not sock:
        return set()
    return {f"127.0.0.1:{sock[1]}", f"localhost:{sock[1]}"}


def _origin_ok(req: web.Request) -> bool:
    """Host va Origin chi duoc la 127.0.0.1:PORT hoac localhost:PORT (PORT la cong dang nghe): chan DNS rebinding."""
    ok = _allowed_hosts(req)
    if req.headers.get("Host") not in ok:
        return False
    o = req.headers.get("Origin")
    return o is None or o in {"http://" + h for h in ok}


def _bad(err, **kw):
    return web.HTTPBadRequest(text=_j({"ok": False, "err": err, **kw}), content_type="application/json")


def make_app(link: Link, cfg, token: str, filt=None, sender=None) -> web.Application:
    from .apps import installed_apps
    from .notif import Filter, Note, app_key, cut_bytes
    filt = filt or Filter(cfg)
    state = {"token_used": False}
    sessions: set[str] = set()

    def authed(req):
        c = req.cookies.get(COOKIE, "")
        cb = c.encode("utf-8", "surrogateescape")
        ok = False
        for sid in sessions:  # khong thoat som: thoi gian khong lo ra cookie nao khop
            ok |= hmac.compare_digest(cb, sid.encode())
        return ok

    @web.middleware
    async def guard(req: web.Request, handler):
        if not _origin_ok(req):
            raise web.HTTPForbidden()
        t = req.query.get("t")
        if req.path == "/" and t is not None and req.method == "GET":
            tb = t.encode("utf-8", "surrogateescape")
            if state["token_used"] or not hmac.compare_digest(tb, token.encode()):
                raise web.HTTPForbidden()
            state["token_used"] = True  # ma tren URL dung mot lan; cookie la gia tri ngau nhien khac
            sid = secrets.token_urlsafe(32)
            sessions.add(sid)
            resp = web.HTTPFound("/")
            resp.set_cookie(COOKIE, sid, httponly=True, samesite="Strict", path="/")
            raise resp
        if not authed(req):
            raise web.HTTPForbidden()
        return await handler(req)

    async def hygiene(req, resp):
        resp.headers["Cache-Control"] = "no-store"
        resp.headers["Referrer-Policy"] = "no-referrer"

    app = web.Application(middlewares=[guard])
    WSS = web.AppKey("wss", set)
    app[WSS] = set()

    async def relay(app_):
        def cb(ev):
            for ws in list(app_[WSS]):
                asyncio.ensure_future(_push(ws, ev))
        link.on_event(cb)
    app.on_startup.append(relay)
    app.on_response_prepare.append(hygiene)

    async def close_ws(app_):
        for ws in list(app_[WSS]):
            await ws.close(code=1001, message=b"shutdown")
    app.on_shutdown.append(close_ws)

    def push(ev):
        for ws in list(app[WSS]):
            asyncio.ensure_future(_push(ws, ev))
    prev_new = filt.on_new
    filt.on_new = lambda n: (prev_new(n) if prev_new else None, push({"evt": "app_seen", "name": n}))

    async def _push(ws, ev):
        try:
            await ws.send_json(ev)
        except Exception:
            app[WSS].discard(ws)

    async def call(cmd, kw=None):
        try:
            return await link.cmd(cmd, 3.0, **(kw or {}))  # timeout co dinh, khong tu body
        except LinkDown as e:
            raise web.HTTPServiceUnavailable(text=_j({"ok": False, "err": "link", "msg": str(e)}),
                                             content_type="application/json")
        except CmdTimeout:
            raise web.HTTPGatewayTimeout(text=_j({"ok": False, "err": "timeout"}), content_type="application/json")
        except DockError as e:
            raise _bad(e.err, key=e.key)
        except ValueError:
            raise _bad("too_long")

    async def body(req) -> dict:
        try:
            d = await req.json()
        except ValueError:
            d = None
        if not isinstance(d, dict):
            raise _bad("json")
        return d

    async def index(req):
        f = STATIC / "index.html"
        if f.is_file():
            return web.FileResponse(f)
        return web.Response(text="Retro", content_type="text/plain")

    async def status(req):
        try:
            r = await link.cmd("status")
        except LinkDown:
            return web.json_response({"link": False})
        except CmdTimeout:
            return web.json_response({"link": True, "err": "timeout"}, status=504)
        r = dict(r)
        r["link"] = True
        return web.json_response(r)

    async def dock_set(req):
        d = await body(req)
        for k, v in d.items():
            if k not in SET_KEYS:
                raise _bad("key", key=k)
            if not isinstance(v, (bool, int, float, str)):
                raise _bad("type", key=k)
            if isinstance(v, float) and not math.isfinite(v):  # NaN/Infinity -> JSON hong tren day
                raise _bad("type", key=k)
            if isinstance(v, str) and not _utf8_ok(v):
                raise _bad("type", key=k)
        return web.json_response(await call("set", d))

    async def wifi_add(req):
        d = await body(req)
        ssid, pw = d.get("ssid"), d.get("pass", "")
        if not isinstance(ssid, str) or not _utf8_ok(ssid) or not 1 <= len(ssid.encode()) <= 32:
            raise _bad("ssid")
        if not isinstance(pw, str) or not _utf8_ok(pw) or not (pw == "" or 8 <= len(pw) <= 63):
            raise _bad("pass")
        return web.json_response(await call("wifi_add", {"ssid": ssid, "pass": pw}))

    async def wifi_forget(req):
        d = await body(req)
        ssid = d.get("ssid")
        if not isinstance(ssid, str) or not _utf8_ok(ssid) or not 1 <= len(ssid.encode()) <= 32:
            raise _bad("ssid")
        return web.json_response(await call("wifi_forget", {"ssid": ssid}))

    async def wifi_scan(req):
        return web.json_response(await call("wifi_scan"))

    async def wifi_list(req):
        return web.json_response(await call("wifi_list"))

    def _name(d, field="name"):
        n = d.get(field)
        if not isinstance(n, str) or not _utf8_ok(n) or len(n.encode()) > 64:
            raise _bad("name")
        return n.strip()

    def _save():
        try:
            cfg.save()
        except OSError:
            log.warning("khong luu duoc cau hinh")
            raise web.HTTPInternalServerError(text=_j({"ok": False, "err": "save"}), content_type="application/json")

    async def apps_list(req):
        return web.json_response({"apps": [
            {"name": k, "enabled": r.enabled, "sound": r.sound, "added_by_user": r.added_by_user,
             "seen": k in filt.seen} for k, r in cfg.apps.items()]})

    async def apps_set(req):
        d = await body(req)
        n = _name(d)
        k = filt.find(n)
        if k is None or not isinstance(d.get("enabled"), bool) or not isinstance(d.get("sound"), bool):
            raise _bad("app")
        cfg.apps[k].enabled, cfg.apps[k].sound = d["enabled"], d["sound"]
        if not d["enabled"] and sender is not None:
            sender.purge(k)
        _save()
        return web.json_response({"ok": True})

    async def apps_add(req):
        from .config import AppRule
        d = await body(req)
        n = unicodedata.normalize("NFC", _name(d))
        if not n:
            raise _bad("name")
        k = filt.find(n)
        if k is None:
            k = n
            cfg.apps[k] = AppRule(True, True, True)
        else:
            cfg.apps[k].enabled = True
            cfg.apps[k].sound = True
            cfg.apps[k].added_by_user = True
        _save()
        return web.json_response({"ok": True, "name": k})

    async def apps_del(req):
        k = filt.find(req.match_info["name"])
        if k is None:
            raise _bad("app")
        del cfg.apps[k]
        if sender is not None:
            sender.purge(k)
        filt.seen.discard(k)
        _save()
        return web.json_response({"ok": True})

    async def apps_installed(req):
        r = await asyncio.get_running_loop().run_in_executor(None, installed_apps)
        return web.json_response({"apps": [{"display": a, "name": b} for a, b in r]})

    async def notify_test(req):
        if sender is None:
            raise _bad("nosender")
        sender.submit(Note("Retro", "Thu thong bao", "Neu thay dong nay la dock da nhan duoc.", True))
        return web.json_response({"ok": True})

    async def ws_handler(req):
        ws = web.WebSocketResponse(heartbeat=20)
        await ws.prepare(req)
        app[WSS].add(ws)
        try:
            await ws.send_json({"evt": "link", "up": link.connected})
            async for _ in ws:
                pass
        finally:
            app[WSS].discard(ws)
        return ws

    app.router.add_get("/", index)
    app.router.add_get("/api/status", status)
    app.router.add_post("/api/dock/set", dock_set)
    app.router.add_post("/api/wifi/add", wifi_add)
    app.router.add_post("/api/wifi/forget", wifi_forget)
    app.router.add_post("/api/wifi/scan", wifi_scan)
    app.router.add_get("/api/wifi/list", wifi_list)
    app.router.add_get("/api/apps", apps_list)
    app.router.add_post("/api/apps", apps_set)
    app.router.add_post("/api/apps/add", apps_add)
    app.router.add_get("/api/apps/installed", apps_installed)
    app.router.add_delete("/api/apps/{name}", apps_del)
    app.router.add_post("/api/notify/test", notify_test)
    app.router.add_get("/ws", ws_handler)
    return app


def _j(d) -> str:
    return json.dumps(d)


async def start_server(app: web.Application):
    """Nghe 127.0.0.1, cong ngau nhien. Tra (runner, port)."""
    runner = web.AppRunner(app, access_log=None, shutdown_timeout=1.0)
    await runner.setup()
    site = web.TCPSite(runner, "127.0.0.1", 0)
    await site.start()
    host, port = runner.addresses[0][:2]
    assert host == "127.0.0.1"
    return runner, port
