"""May chu web cuc bo: chi 127.0.0.1, moi yeu cau can cookie phien, WebSocket kiem Origin.
Khong log than yeu cau (mat khau Wi-Fi) va khong bat access log (URL dau tien mang token)."""
import asyncio
import collections
import hmac
import json
import math
import logging
import os
import re
import secrets
import concurrent.futures
import unicodedata
from pathlib import Path
from urllib.parse import urlencode

import aiohttp
from aiohttp import web, web_fileresponse

from . import imgconv, imgsend
from .link import CmdTimeout, DockError, Link, LinkDown

log = logging.getLogger("retro.web")
web_fileresponse.CONTENT_TYPES.add_type("font/woff2", ".woff2")
COOKIE = "retro_session"
STATIC = Path(__file__).parent / "static"
WSS = web.AppKey("wss", set)  # o muc module: AppKey doc ten module tu khung goi, tao trong coroutine cua luong khac thi loi


BG_MAX = 8 * 1024 * 1024
IDLE_SRC_MAX = 20 * 1024 * 1024
IDLE_SRC_KEEP = 3
BG_NAME_RE = re.compile(r"^user\.(jpg|png|webp)$")
BG_MIME = {"jpg": "image/jpeg", "png": "image/png", "webp": "image/webp"}
GEO_URL = "https://geocoding-api.open-meteo.com/v1/search"
SET_KEYS = {"brightness", "theme", "clock", "idleSec", "sound", "tempOffset", "wifi", "lat", "lon", "city", "idleClock"}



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


def image_kind(head: bytes) -> str | None:
    """Doan dinh dang bang byte dau file: jpg | png | webp, khong thi None. Khong tin Content-Type hay ten file."""
    if head[:3] == b"\xff\xd8\xff":
        return "jpg"
    if head[:8] == b"\x89PNG\r\n\x1a\n":
        return "png"
    if head[:4] == b"RIFF" and head[8:12] == b"WEBP":
        return "webp"
    return None


def geo_url(q: str) -> str:
    return GEO_URL + "?" + urlencode({"name": q, "language": "vi", "count": 8})


async def _geo_fetch(url: str) -> dict:
    """Goi Open-Meteo geocoding (chi gui chuoi tim kiem). Test thay ham nay bang ham gia."""
    async with aiohttp.ClientSession(timeout=aiohttp.ClientTimeout(total=6)) as s:
        async with s.get(url, headers={"Accept": "application/json"}) as r:
            if r.status != 200:
                raise OSError(f"geo {r.status}")
            return await r.json(content_type=None)


def _bad(err, **kw):
    return web.HTTPBadRequest(text=_j({"ok": False, "err": err, **kw}), content_type="application/json")


class _Stale(Exception):
    pass


def _fail(cls, err, msg):
    return cls(text=_j({"ok": False, "err": err, "msg": msg}), content_type="application/json")


def make_app(link: Link, cfg, token: str, filt=None, sender=None, rotate=None) -> web.Application:
    """rotate: ham khong doi so, goi sau moi lan doi ma dang nhap thanh cong, tra ma moi (cho ban chay thu hai)."""
    from . import autostart
    from .apps import installed_apps
    from .notif import Filter, Note, app_key, cut_bytes
    filt = filt or Filter(cfg)
    state = {"token_used": False, "token": token}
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
            if state["token_used"] or not hmac.compare_digest(tb, state["token"].encode()):
                raise web.HTTPForbidden()
            if rotate is not None:
                try:
                    state["token"] = rotate()  # ma moi, van dung mot lan
                except OSError:
                    log.warning("khong ghi duoc ma dang nhap moi, dung ma mot lan")
                    state["token_used"] = True
            else:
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
        sender.submit(Note("Retro", "Thử thông báo", "Nếu thấy dòng này là dock đã nhận được.", True, force=True))
        return web.json_response({"ok": True})

    async def autostart_get(req):
        return web.json_response({"ok": True, "on": autostart.is_enabled()})

    async def autostart_set(req):
        d = await body(req)
        if set(d) != {"on"} or not isinstance(d["on"], bool):
            raise _bad("on")
        try:
            autostart.set_enabled(d["on"])
        except OSError:
            log.warning("khong ghi duoc muc tu khoi dong")
            raise web.HTTPInternalServerError(text=_j({"ok": False, "err": "save"}), content_type="application/json")
        return web.json_response({"ok": True, "on": autostart.is_enabled()})

    def bg_json():
        b = cfg.bg
        user = bool(BG_NAME_RE.match(b.path)) and (cfg.path.parent / "bg" / b.path).is_file()
        return {"mode": b.mode if (b.mode != "image" or user) else "theme", "preset": b.preset,
                "color": b.color, "alpha": b.alpha, "image": user}

    async def bg_get(req):
        return web.json_response(bg_json())

    async def bg_set(req):
        from .config import ALPHA_MAX, ALPHA_MIN, BG_MODES, BG_PRESETS, COLOR_RE
        d = await body(req)
        if set(d) - {"mode", "preset", "color", "alpha"}:
            raise _bad("key")
        b = cfg.bg
        new = {}
        if "mode" in d:
            if d["mode"] not in BG_MODES or (d["mode"] == "image" and not bg_json()["image"]):
                raise _bad("mode")
            new["mode"] = d["mode"]
        if "preset" in d:
            if d["preset"] not in BG_PRESETS:
                raise _bad("preset")
            new["preset"] = d["preset"]
        if "color" in d:
            if not isinstance(d["color"], str) or not COLOR_RE.match(d["color"]):
                raise _bad("color")
            new["color"] = d["color"].lower()
        if "alpha" in d:
            a = d["alpha"]
            if not isinstance(a, int) or isinstance(a, bool) or not ALPHA_MIN <= a <= ALPHA_MAX:
                raise _bad("alpha")
            new["alpha"] = a
        for k, v in new.items():
            setattr(b, k, v)
        _save()
        return web.json_response({"ok": True, **bg_json()})

    async def bg_upload(req):
        """Than yeu cau la byte anh tho. Toi da 8 MB, chi JPEG/PNG/WebP, kiem bang byte dau file."""
        cl = req.content_length
        if cl is not None and cl > BG_MAX:
            raise web.HTTPRequestEntityTooLarge(max_size=BG_MAX, actual_size=cl)
        data = bytearray()
        async for chunk in req.content.iter_chunked(65536):
            data += chunk
            if len(data) > BG_MAX:
                raise web.HTTPRequestEntityTooLarge(max_size=BG_MAX, actual_size=len(data))
        kind = image_kind(bytes(data[:16]))
        if kind is None or len(data) < 32:
            raise _bad("image")
        bgdir = cfg.path.parent / "bg"
        bgdir.mkdir(parents=True, exist_ok=True)
        name = f"user.{kind}"
        tmp = bgdir / (name + ".tmp")
        try:
            tmp.write_bytes(bytes(data))
            os.replace(tmp, bgdir / name)
        except OSError:
            try:
                tmp.unlink()
            except OSError:
                pass
            log.warning("khong luu duoc anh nen")
            raise web.HTTPInternalServerError(text=_j({"ok": False, "err": "save"}), content_type="application/json")
        for other in BG_MIME:
            if other != kind:
                try:
                    (bgdir / f"user.{other}").unlink()
                except OSError:
                    pass
        cfg.bg.mode, cfg.bg.path = "image", name
        _save()
        return web.json_response({"ok": True, **bg_json()})

    async def bg_image(req):
        m = BG_NAME_RE.match(cfg.bg.path)
        f = cfg.path.parent / "bg" / cfg.bg.path
        if not m or not f.is_file():
            raise web.HTTPNotFound()
        return web.Response(body=f.read_bytes(), content_type=BG_MIME[m.group(1)],
                            headers={"X-Content-Type-Options": "nosniff"})

    async def geo(req):
        q = unicodedata.normalize("NFC", req.query.get("q", "")).strip()
        if not 1 <= len(q) <= 64 or not _utf8_ok(q) or any(ord(c) < 32 for c in q):
            raise _bad("q")
        try:
            raw = await _geo_fetch(geo_url(q))
            res = raw.get("results") or []
        except (OSError, aiohttp.ClientError, asyncio.TimeoutError, ValueError, AttributeError):
            raise web.HTTPBadGateway(text=_j({"ok": False, "err": "geo"}), content_type="application/json")
        out = []
        for r in res if isinstance(res, list) else []:
            try:
                lat, lon, name = float(r["latitude"]), float(r["longitude"]), str(r["name"])
            except (KeyError, TypeError, ValueError):
                continue
            if not (math.isfinite(lat) and math.isfinite(lon) and -90 <= lat <= 90 and -180 <= lon <= 180):
                continue
            out.append({"name": name[:64], "admin1": str(r.get("admin1") or "")[:64],
                        "country": str(r.get("country") or "")[:64], "lat": round(lat, 4), "lon": round(lon, 4),
                        "tz": str(r.get("timezone") or "")[:40]})
        return web.json_response({"ok": True, "results": out[:8]})

    # ---------- man cho: anh nguon giu trong RAM (toi da 3), gui qua USB tung khoi ----------
    idle = {"srcs": collections.OrderedDict(), "task": None, "pv": 0}
    # MOI viec xu ly anh (giai ma, xem truoc, doi RV1) qua mot luong duy nhat: khong bao gio chay song song
    pool = concurrent.futures.ThreadPoolExecutor(1, thread_name_prefix="img")

    async def close_pool(app_):
        pool.shutdown(wait=False, cancel_futures=True)
    app.on_cleanup.append(close_pool)

    def idle_src(d):
        k = d.get("id")
        src = idle["srcs"].get(k) if isinstance(k, str) else None
        if src is None:
            raise _fail(web.HTTPNotFound, "src", "Ảnh nguồn không còn, hãy chọn lại")
        idle["srcs"].move_to_end(k)
        return src

    def idle_crop(d):
        c = d.get("crop")
        if not isinstance(c, list) or len(c) != 4 or not all(
                isinstance(v, (int, float)) and not isinstance(v, bool) and math.isfinite(v) for v in c):
            raise _fail(web.HTTPBadRequest, "crop", "Khung cắt không hợp lệ")
        return c

    def idle_free():
        t = idle["task"]
        if t is not None and not t.done():
            raise _fail(web.HTTPConflict, "busy", "Đang gửi ảnh lên dock, đợi xong rồi thử lại")

    async def idle_run(fn, *a):
        try:
            return await asyncio.get_running_loop().run_in_executor(pool, fn, *a)
        except imgconv.ImgError as e:
            raise _fail(web.HTTPBadRequest, "image", str(e))

    async def idle_dock(cmd, **kw):
        idle_free()
        try:
            return await link.cmd(cmd, 3.0, **kw)
        except LinkDown:
            raise _fail(web.HTTPServiceUnavailable, "link", "Mất kết nối dock, thử lại sau")
        except CmdTimeout:
            raise _fail(web.HTTPGatewayTimeout, "timeout", "Dock không trả lời kịp")
        except DockError as e:
            raise _fail(web.HTTPBadRequest, e.err, imgsend.dock_msg(e.err))

    def _too_big(n):
        return web.HTTPRequestEntityTooLarge(max_size=IDLE_SRC_MAX, actual_size=n, content_type="application/json",
                                             text=_j({"ok": False, "err": "big", "msg": "Ảnh quá lớn, tối đa 20 MB"}))

    async def idle_upload(req):
        """Multipart, mot phan "file", toi da 20 MB doc theo khoi. Giu byte goc trong RAM, tra {id, w, h, frames}."""
        cl = req.content_length
        if cl is not None and cl > IDLE_SRC_MAX + 65536:
            raise _too_big(cl)
        try:
            reader = await req.multipart()
            part = await reader.next()
        except (ValueError, AssertionError, KeyError):
            raise _bad("image")
        if part is None or getattr(part, "name", None) != "file" or part.filename is None:
            raise _bad("image")
        data = bytearray()
        while True:
            chunk = await part.read_chunk(65536)
            if not chunk:
                break
            data += chunk
            if len(data) > IDLE_SRC_MAX:
                raise _too_big(len(data))
        src = await idle_run(imgconv.load, bytes(data))
        sid = secrets.token_urlsafe(9)
        idle["srcs"][sid] = src
        while len(idle["srcs"]) > IDLE_SRC_KEEP:
            idle["srcs"].popitem(last=False)
        return web.json_response({"ok": True, "id": sid, "w": src.size[0], "h": src.size[1], "frames": src.frames})

    async def idle_preview(req):
        d = await body(req)
        src, crop = idle_src(d), idle_crop(d)
        idle["pv"] += 1
        gen = idle["pv"]

        def job():
            if idle["pv"] != gen:   # co yeu cau xem truoc moi hon da toi: bo qua cai cu
                raise _Stale()
            return imgconv.preview_png(src, crop)
        try:
            png = await idle_run(job)
        except _Stale:
            raise _fail(web.HTTPConflict, "stale", "Đã có yêu cầu xem trước mới hơn")
        return web.Response(body=png, content_type="image/png")

    async def idle_send(req):
        d = await body(req)
        src, crop = idle_src(d), idle_crop(d)
        name = d.get("name", "")
        if not isinstance(name, str) or not _utf8_ok(name):
            raise _bad("name")
        name = name[:512]   # ten qua dai thi cat (clean_name cat tiep con 40 ky tu), khong tu choi
        idle_free()
        if not link.connected:
            raise _fail(web.HTTPServiceUnavailable, "link", "Mất kết nối dock, thử lại sau")
        name = imgsend.clean_name(name)

        async def job():
            try:
                data = await asyncio.get_running_loop().run_in_executor(pool, imgconv.convert, src, crop)
                push({"evt": "img_progress", "type": "img_progress", "pct": 0})
                k = await imgsend.send(link, data, name, lambda p: push({"evt": "img_progress", "type": "img_progress", "pct": p}))
                push({"evt": "img_done", "type": "img_done", "file": k})
            except (imgconv.ImgError, imgsend.SendError) as e:
                push({"evt": "img_error", "type": "img_error", "msg": str(e)})
            except asyncio.CancelledError:
                raise
            except Exception:
                log.exception("gui anh loi")
                push({"evt": "img_error", "type": "img_error", "msg": "Không gửi được ảnh, hãy thử lại"})
        idle["task"] = asyncio.ensure_future(job())
        return web.json_response({"ok": True})

    async def idle_list(req):
        r = await idle_dock("img_list")
        return web.json_response({"ok": True, "items": r.get("items", []), "total": r.get("total", 0), "used": r.get("used", 0)})

    async def idle_order(req):
        d = await body(req)
        fs = d.get("files")
        if not isinstance(fs, list) or len(fs) > 32 or not all(isinstance(f, int) and not isinstance(f, bool) for f in fs):
            raise _bad("files")
        await idle_dock("img_order", files=fs)
        return web.json_response({"ok": True})

    async def idle_del(req):
        try:
            k = int(req.match_info["file"])
        except ValueError:
            raise _bad("file")
        await idle_dock("img_del", file=k)
        return web.json_response({"ok": True})

    async def stop_idle(app_):
        t = idle["task"]
        if t is not None and not t.done():
            t.cancel()
            await asyncio.gather(t, return_exceptions=True)
    app.on_shutdown.append(stop_idle)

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
    app.router.add_get("/api/autostart", autostart_get)
    app.router.add_post("/api/autostart", autostart_set)
    app.router.add_get("/api/bg", bg_get)
    app.router.add_post("/api/bg", bg_set)
    app.router.add_post("/api/bg/upload", bg_upload)
    app.router.add_get("/api/bg/image", bg_image)
    app.router.add_get("/api/geo", geo)
    app.router.add_post("/api/idle/src", idle_upload)
    app.router.add_post("/api/idle/preview", idle_preview)
    app.router.add_post("/api/idle/send", idle_send)
    app.router.add_get("/api/idle/list", idle_list)
    app.router.add_post("/api/idle/order", idle_order)
    app.router.add_delete("/api/idle/{file}", idle_del)
    app.router.add_get("/ws", ws_handler)
    app.router.add_static("/static", STATIC, follow_symlinks=False)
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
