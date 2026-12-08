"""Bat thong bao D-Bus, loc theo app, gui sang dock. Noi dung thong bao khong bao gio ghi ra dia hay log; chi log ten app."""
import asyncio
import html
import logging
import re
import unicodedata
from collections import deque
from dataclasses import dataclass
from typing import Awaitable, Callable

from .link import Link

log = logging.getLogger("retro.notif")
UNKNOWN = "Không rõ"


@dataclass
class Note:
    app: str
    sender: str
    body: str
    sound: bool


def app_key(name: str) -> str:
    return unicodedata.normalize("NFC", name or "").casefold().strip()


def cut_bytes(s: str, n: int) -> str:
    b = s.encode("utf-8", "replace")
    if len(b) <= n:
        return s
    return b[:n].decode("utf-8", "ignore")


def clean_body(s: str) -> str:
    return html.unescape(re.sub(r"<[^>]*>", "", s))


class Filter:
    def __init__(self, cfg):
        self.cfg = cfg
        self.seen: set[str] = set()
        self.on_new: Callable[[str], None] | None = None

    def find(self, name: str) -> str | None:
        k = app_key(name)
        for existing in self.cfg.apps:
            if app_key(existing) == k:
                return existing
        return None

    def decide(self, app_name: str, summary: str, body: str) -> Note | None:
        from .config import AppRule
        name = unicodedata.normalize("NFC", app_name or "").strip()
        key = self.find(name)
        if key is None:
            key = name
            self.cfg.apps[key] = AppRule(enabled=False, sound=True, added_by_user=False)
            log.info("app moi: %r (tat)", name or UNKNOWN)
        if key not in self.seen:
            self.seen.add(key)
            if self.on_new:
                self.on_new(key)
        rule = self.cfg.apps[key]
        if not rule.enabled:
            return None
        return Note(cut_bytes(key or UNKNOWN, 32), cut_bytes(summary or "", 64),
                    cut_bytes(clean_body(body or ""), 1024), rule.sound)


class NotifyMonitor:
    async def run(self, on_note: Callable[[str, str, str], Awaitable[None]]) -> None:
        from dbus_next import BusType, Message, MessageType
        from dbus_next.aio import MessageBus
        bus = await MessageBus(bus_type=BusType.SESSION).connect()
        rule = "type='method_call',interface='org.freedesktop.Notifications',member='Notify'"
        await bus.call(Message(destination="org.freedesktop.DBus", path="/org/freedesktop/DBus",
                               interface="org.freedesktop.DBus.Monitoring", member="BecomeMonitor",
                               signature="asu", body=[[rule], 0]))

        def handler(msg):
            if (msg.message_type != MessageType.METHOD_CALL or msg.member != "Notify"
                    or msg.interface != "org.freedesktop.Notifications" or len(msg.body) < 5):
                return
            try:
                a, s, b = str(msg.body[0]), str(msg.body[3]), str(msg.body[4])
            except Exception:
                return
            asyncio.ensure_future(self._safe(on_note, a, s, b))
        bus.add_message_handler(handler)
        try:
            await bus.wait_for_disconnect()
        finally:
            bus.disconnect()

    @staticmethod
    async def _safe(cb, a, s, b):
        try:
            await cb(a, s, b)
        except Exception:
            log.exception("loi xu ly thong bao")


class Sender:
    MAX = 20

    def __init__(self, link: Link):
        self.link = link
        self.q: deque[Note] = deque()
        self._ev = asyncio.Event()
        self._task: asyncio.Task | None = None

    def submit(self, note: Note) -> None:
        if len(self.q) >= self.MAX:
            self.q.popleft()
        self.q.append(note)
        self._ev.set()
        if self._task is None or self._task.done():
            self._task = asyncio.ensure_future(self._worker())

    async def _worker(self):
        while True:
            while self.q:
                n = self.q.popleft()
                try:
                    await self.link.cmd("notify", app=n.app, sender=n.sender, body=n.body, beep=n.sound)
                except asyncio.CancelledError:
                    raise
                except Exception as e:
                    log.warning("bo thong bao cua %r: %s", n.app, type(e).__name__)
            self._ev.clear()
            try:
                await asyncio.wait_for(self._ev.wait(), 5)
            except asyncio.TimeoutError:
                return

    async def close(self):
        if self._task:
            self._task.cancel()
            try:
                await self._task
            except BaseException:
                pass
