"""Cong USB toi dock: doc theo khoi (CH343 lam rot byte neu readline tung byte), tu noi lai, gan id cho lenh.

Dung pyserial-asyncio (Protocol::data_received nhan tung khoi byte) thay vi tu viet vong doc: no la lop mong
tren pyserial, da dung add_reader cua asyncio, khong can luong rieng. Noi dung lenh khong bao gio ghi vao log
(lenh wifi_add mang mat khau): chi log ten lenh.
"""
import asyncio
import json
import logging
import time
from typing import Callable

import serial
import serial.tools.list_ports
import serial_asyncio

log = logging.getLogger("retro.link")

DOCK_VID, DOCK_PID = 0x1A86, 0x55D3  # CH343; khong nhan Super Mini 303a:1001
HELLO_WAIT = 1.5     # cho hello khoi dong truoc khi hoi bang lenh hello
HELLO_BUDGET = 5.0   # tong thoi gian cho dock san sang (hello su kien HOAC tra loi lenh hello)
MAX_FRAME = 2000     # dock gioi han dong 2048 byte; qua la dock tra "line too long" voi id null
MAX_LINE = 8192


class LinkDown(Exception):
    pass


class CmdTimeout(Exception):
    """Mot lenh khong duoc tra loi trong han; cong van noi (khac LinkDown)."""


class DockError(Exception):
    def __init__(self, err, key=None, reply=None):
        super().__init__(err)
        self.err = err
        self.key = key
        self.reply = reply or {}  # ca dong tra loi (vd img_chunk loi offset kem have)


def find_dock_port() -> str | None:
    for p in serial.tools.list_ports.comports():
        if p.vid == DOCK_VID and p.pid == DOCK_PID:
            return p.device
    return None


class _Proto(asyncio.Protocol):
    def __init__(self, on_line, on_lost):
        self.on_line, self.on_lost = on_line, on_lost
        self.buf = b""

    def data_received(self, data: bytes):
        self.buf += data
        while True:
            i = self.buf.find(b"\n")
            if i < 0:
                break
            line, self.buf = self.buf[:i], self.buf[i + 1:]
            self.on_line(line)
        if len(self.buf) > MAX_LINE:  # rac khong co xuong dong: bo di
            self.buf = b""

    def connection_lost(self, exc):
        self.on_lost()


class Link:
    def __init__(self, find_port: Callable[[], str | None], baud: int = 921600):
        self.find_port, self.baud = find_port, baud
        self.connected = False
        self._cbs: list[Callable[[dict], None]] = []
        self._pending: dict[int, asyncio.Future] = {}
        self._next_id = 0
        self._transport = None
        self._lost: asyncio.Event | None = None
        self._hello: asyncio.Event | None = None
        self._alive = False       # dock da san sang (da qua hello) trong phien nay
        self._tasks: set[asyncio.Task] = set()

    def on_event(self, cb):
        self._cbs.append(cb)

    def _emit(self, ev: dict):
        for cb in list(self._cbs):
            try:
                cb(ev)
            except Exception:
                log.exception("on_event callback loi")

    # --- doc ---
    def _on_line(self, raw: bytes):
        s = raw.decode("utf-8", "replace")
        i = s.find("{")  # mo cong co the reset dock: rac ROM nam truoc JSON tren cung dong
        if i < 0:
            return
        try:
            d = json.loads(s[i:])
        except ValueError:
            return
        if not isinstance(d, dict):
            return
        if "evt" in d:
            if d["evt"] == "hello":
                if self._hello is not None:
                    self._hello.set()
                if self._alive:  # dock khoi dong lai giua phien: mat gio, lenh dang cho khong bao gio duoc tra loi
                    log.warning("dock khoi dong lai")
                    self._fail_pending(CmdTimeout("dock khoi dong lai"))
                    self._emit({"evt": "dock_reboot"})
                    t = asyncio.ensure_future(self._sync_time())
                    self._tasks.add(t)
                    t.add_done_callback(self._tasks.discard)
                    return
            if self.connected or d["evt"] == "hello":
                self._emit(d)
            return
        fut = self._pending.pop(d.get("id"), None)
        if fut is not None and not fut.done():
            fut.set_result(d)

    def _on_lost(self):
        if self._lost is not None:
            self._lost.set()
        self._fail_pending()

    def _fail_pending(self, exc: Exception | None = None):
        p, self._pending = self._pending, {}
        for f in p.values():
            if not f.done():
                f.set_exception(exc or LinkDown("mat ket noi dock"))

    async def _sync_time(self):
        try:
            await self._send("time", 2.0, {"epoch": int(time.time())})
        except (LinkDown, CmdTimeout, DockError) as e:
            log.warning("gui time loi: %s", e)

    # --- lenh ---
    async def cmd(self, cmd: str, timeout: float = 3.0, **kw) -> dict:
        if not self.connected:
            raise LinkDown("chua noi dock")
        return await self._send(cmd, timeout, kw)

    async def _send(self, cmd, timeout, kw) -> dict:
        tr = self._transport
        if tr is None or tr.is_closing():
            raise LinkDown("chua noi dock")
        i = self._next_id + 1
        line = (json.dumps(dict(id=i, cmd=cmd, **kw), ensure_ascii=False) + "\n").encode()
        if len(line) > MAX_FRAME:
            raise ValueError("lenh qua dai")  # khong gui gi toi dock
        self._next_id = i
        fut = asyncio.get_running_loop().create_future()
        self._pending[i] = fut
        try:
            tr.write(line)
            r = await asyncio.wait_for(fut, timeout)
        except asyncio.TimeoutError:
            raise CmdTimeout("dock khong tra loi: " + cmd) from None
        finally:
            self._pending.pop(i, None)
        if not r.get("ok"):
            raise DockError(r.get("err", "loi"), r.get("key"), r)
        return r

    # --- vong chinh ---
    async def run(self) -> None:
        while True:
            try:
                await self._session()
            except asyncio.CancelledError:
                self._teardown()
                raise
            except Exception as e:
                log.warning("cong dock loi: %s", e)
            self._teardown()
            await asyncio.sleep(1.0)

    def _teardown(self):
        was = self.connected
        self.connected = False
        self._alive = False
        if self._transport is not None:
            self._transport.close()
            self._transport = None
        self._fail_pending()
        if was:
            log.info("mat ket noi dock")
            self._emit({"evt": "link", "up": False})

    async def _wait_ready(self, port) -> bool:
        """Cho dock san sang trong HELLO_BUDGET: su kien hello khoi dong HOAC tra loi (bat ky) cho lenh hello hoi.
        Khong bao gio dong cong khi chua het ngan sach, de dock khong bi reset lai lien tuc."""
        loop = asyncio.get_running_loop()
        deadline = loop.time() + HELLO_BUDGET
        try:
            await asyncio.wait_for(self._hello.wait(), HELLO_WAIT)
            return True
        except asyncio.TimeoutError:
            pass
        hello = asyncio.ensure_future(self._hello.wait())
        lost = asyncio.ensure_future(self._lost.wait())
        probe = asyncio.ensure_future(self._send("hello", max(0.1, deadline - loop.time()), {}))
        waiting = {hello, lost, probe}
        try:
            while waiting:
                done, _ = await asyncio.wait(waiting, timeout=max(0.0, deadline - loop.time()),
                                             return_when=asyncio.FIRST_COMPLETED)
                if not done:
                    break
                if lost in done:
                    return False
                if hello in done:
                    return True
                if probe in done:
                    waiting.discard(probe)
                    if probe.exception() is None or isinstance(probe.exception(), DockError):
                        return True  # ok:false van la dock dang song
            log.warning("dock khong san sang tren %s", port)
            return False
        finally:
            for t in (hello, lost, probe):
                t.cancel()
            await asyncio.gather(hello, lost, probe, return_exceptions=True)

    async def _session(self):
        port = self.find_port()
        if not port:
            return
        loop = asyncio.get_running_loop()
        self._lost, self._hello = asyncio.Event(), asyncio.Event()
        self._transport, _ = await serial_asyncio.create_serial_connection(
            loop, lambda: _Proto(self._on_line, self._on_lost), port, baudrate=self.baud)
        self._alive = False
        if not await self._wait_ready(port):
            return
        self._alive = True
        try:
            await self._send("time", 2.0, {"epoch": int(time.time())})
        except LinkDown:
            return
        except (CmdTimeout, DockError) as e:
            log.warning("gui time loi: %s", e)
        self.connected = True
        log.info("da noi dock tren %s", port)
        self._emit({"evt": "link", "up": True})
        await self._lost.wait()
