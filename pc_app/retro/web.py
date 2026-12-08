"""May chu web cuc bo: chi 127.0.0.1, moi yeu cau can cookie phien, WebSocket kiem Origin.
Khong log than yeu cau (mat khau Wi-Fi) va khong bat access log (URL dau tien mang token)."""
import asyncio
import hmac
import logging
from pathlib import Path
from urllib.parse import urlsplit

from aiohttp import web

from .link import DockError, Link, LinkDown

log = logging.getLogger("retro.web")
COOKIE = "retro_session"
STATIC = Path(__file__).parent / "static"


def _origin_ok(req: web.Request) -> bool:
    o = req.headers.get("Origin")
    if o is None:
        return True
    return urlsplit(o).netloc == req.headers.get("Host") and urlsplit(o).scheme == "http"


def make_app(link: Link, cfg, token: str) -> web.Application:
    def authed(req):
        c = req.cookies.get(COOKIE, "")
        return hmac.compare_digest(c.encode(), token.encode())

    @web.middleware
    async def guard(req: web.Request, handler):
        t = req.query.get("t")
        if req.path == "/" and t is not None and req.method == "GET":
            if not hmac.compare_digest(t.encode(), token.encode()):
                raise web.HTTPForbidden()
            resp = web.HTTPFound("/")
            resp.set_cookie(COOKIE, token, httponly=True, samesite="Strict", path="/")
            raise resp
        if not authed(req) or not _origin_ok(req):
            raise web.HTTPForbidden()
        return await handler(req)

    app = web.Application(middlewares=[guard])
    WSS = web.AppKey("wss", set)
    app[WSS] = set()

    async def relay(app_):
        def cb(ev):
            for ws in list(app_[WSS]):
                asyncio.ensure_future(_push(ws, ev))
        link.on_event(cb)
    app.on_startup.append(relay)

    async def _push(ws, ev):
        try:
            await ws.send_json(ev)
        except Exception:
            app[WSS].discard(ws)

    async def call(cmd, timeout=3.0, **kw):
        try:
            r = await link.cmd(cmd, timeout, **kw)
        except LinkDown as e:
            raise web.HTTPServiceUnavailable(text=_j({"ok": False, "err": "link", "msg": str(e)}),
                                             content_type="application/json")
        except DockError as e:
            raise web.HTTPBadRequest(text=_j({"ok": False, "err": e.err, "key": e.key}),
                                     content_type="application/json")
        return r

    async def body(req) -> dict:
        try:
            d = await req.json()
        except ValueError:
            d = None
        if not isinstance(d, dict):
            raise web.HTTPBadRequest(text=_j({"ok": False, "err": "json"}), content_type="application/json")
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
        r = dict(r)
        r["link"] = True
        return web.json_response(r)

    async def dock_set(req):
        d = await body(req)
        d.pop("id", None); d.pop("cmd", None)
        return web.json_response(await call("set", **d))

    async def wifi_add(req):
        d = await body(req)
        ssid, pw = d.get("ssid"), d.get("pass", "")
        if not isinstance(ssid, str) or not ssid or not isinstance(pw, str):
            raise web.HTTPBadRequest(text=_j({"ok": False, "err": "args"}), content_type="application/json")
        try:
            r = await call("wifi_add", ssid=ssid, **{"pass": pw})
        finally:
            del pw, d
        return web.json_response(r)

    async def wifi_forget(req):
        d = await body(req)
        if not isinstance(d.get("ssid"), str):
            raise web.HTTPBadRequest(text=_j({"ok": False, "err": "args"}), content_type="application/json")
        return web.json_response(await call("wifi_forget", ssid=d["ssid"]))

    async def wifi_scan(req):
        return web.json_response(await call("wifi_scan"))

    async def wifi_list(req):
        return web.json_response(await call("wifi_list"))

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
    app.router.add_get("/ws", ws_handler)
    return app


def _j(d) -> str:
    import json
    return json.dumps(d)


async def start_server(app: web.Application):
    """Nghe 127.0.0.1, cong ngau nhien. Tra (runner, port)."""
    runner = web.AppRunner(app, access_log=None)
    await runner.setup()
    site = web.TCPSite(runner, "127.0.0.1", 0)
    await site.start()
    host, port = runner.addresses[0][:2]
    assert host == "127.0.0.1"
    return runner, port
