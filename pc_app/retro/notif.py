"""Bat thong bao D-Bus, loc theo app, gui sang dock. Noi dung thong bao khong bao gio ghi ra dia hay log; chi log ten app."""
import asyncio
import html
import logging
import re
import unicodedata
from collections import deque
from dataclasses import dataclass
from typing import Awaitable, Callable

from .link import MAX_FRAME, Link

log = logging.getLogger("retro.notif")
UNKNOWN = "Không rõ"


@dataclass
class Note:
    app: str
    sender: str
    body: str
    sound: bool
    key: str = ""  # khoa trong cfg.apps (de kiem lai luc gui / xoa khoi hang doi)
    force: bool = False  # thong bao thu tu giao dien: khong qua bo loc app


def app_key(name: str) -> str:
    return unicodedata.normalize("NFC", name or "").casefold().strip()


def cut_bytes(s: str, n: int) -> str:
    b = s.encode("utf-8", "replace")
    if len(b) <= n:
        return s
    return b[:n].decode("utf-8", "ignore")


RAW_MAX = 8192
_C0 = re.compile(r"[\x00-\x09\x0b-\x1f\x7f]")
_SPECIAL = re.compile(r"[>\"']")


def strip_tags(s: str) -> str:
    """Bo the markup, tuyen tinh; '<' chi mo the khi theo sau la chu cai, '/' hoac '!'. Ngoac kep trong thuoc tinh duoc ton trong."""
    out = []
    i, n = 0, len(s)
    no_close = False
    while i < n:
        j = s.find("<", i)
        if j < 0 or no_close:
            out.append(s[i:])
            break
        out.append(s[i:j])
        nxt = s[j + 1:j + 2]
        if not (nxt.isalpha() or nxt in ("/", "!")):
            out.append("<")
            i = j + 1
            continue
        k, q = j + 1, None
        while True:
            m = _SPECIAL.search(s, k)
            if m is None:
                k = -1
                break
            c = m.group()
            if q:
                if c == q:
                    q = None
            elif c == ">":
                k = m.end()
                break
            else:
                q = c
            k = m.end()
        if k < 0:
            # Quet toi cuoi khong gap '>' (ke ca khi con ngoac kep mo): phan con lai coi la chu,
            # khong quet lai tu moi '<' sau (tranh O(n^2)).
            no_close = True
            out.append("<")
            i = j + 1
            continue
        i = k
    return "".join(out)


def clean_body(s: str) -> str:
    return _C0.sub("", html.unescape(strip_tags(s[:RAW_MAX])))


def frame_len(app: str, sender: str, body: str, beep: bool) -> int:
    import json
    return len(json.dumps(dict(id=99999999, cmd="notify", app=app, sender=sender, body=body, beep=beep),
                          ensure_ascii=False).encode()) + 1


class Filter:
    MAX_AUTO = 200

    def __init__(self, cfg):
        self.cfg = cfg
        self.seen: set[str] = set()
        self.on_new: Callable[[str], None] | None = None
        self._idx: dict[str, str] = {}
        self._n = -1

    def reindex(self) -> None:
        idx: dict[str, str] = {}
        for k, r in self.cfg.apps.items():
            ak = app_key(k)
            if ak not in idx or not r.enabled:  # trung khoa (file sua tay): uu tien ban tat
                idx[ak] = k
        self._idx, self._n = idx, len(self.cfg.apps)

    def find(self, name: str) -> str | None:
        if self._n != len(self.cfg.apps):
            self.reindex()
        k = self._idx.get(app_key(name))
        if k is not None and k not in self.cfg.apps:
            self.reindex()
            k = self._idx.get(app_key(name))
        return k

    def allows(self, note: Note) -> bool:
        r = self.cfg.apps.get(note.key)
        return bool(r and r.enabled)

    def _evict(self, keep: str) -> None:
        auto = [k for k, r in self.cfg.apps.items() if not r.added_by_user and not r.enabled]
        while len(auto) > self.MAX_AUTO:
            k = auto.pop(0)
            if k == keep:
                continue
            del self.cfg.apps[k]
            self.seen.discard(k)
        self.reindex()

    def decide(self, app_name: str, summary: str, body: str) -> Note | None:
        from .config import AppRule
        name = cut_bytes(unicodedata.normalize("NFC", app_name or "").strip(), 64)
        key = self.find(name)
        if key is None:
            key = name
            self.cfg.apps[key] = AppRule(enabled=False, sound=True, added_by_user=False)
            log.info("app moi: %r (tat)", name or UNKNOWN)
            self._evict(key)
            if not self.cfg.corrupt:
                try:
                    self.cfg.save()
                except OSError:
                    log.warning("khong luu duoc cau hinh")
        if key not in self.seen:
            self.seen.add(key)
            if self.on_new:
                self.on_new(key)
        rule = self.cfg.apps[key]
        if not rule.enabled:
            return None
        app, snd = cut_bytes(key or UNKNOWN, 32), cut_bytes(_C0.sub("", summary or ""), 64)
        text = cut_bytes(clean_body(body or ""), 1024)
        over = frame_len(app, snd, text, rule.sound) - MAX_FRAME
        while over > 0 and text:
            text = cut_bytes(text, max(0, len(text.encode()) - over))
            over = frame_len(app, snd, text, rule.sound) - MAX_FRAME
        return Note(app, snd, text, rule.sound, key)


class NotifyMonitor:
    async def run(self, on_note: Callable[[str, str, str], Awaitable[None]]) -> None:
        from dbus_next import BusType, Message, MessageType
        from dbus_next.aio import MessageBus
        bus = await MessageBus(bus_type=BusType.SESSION).connect()
        rule = "type='method_call',interface='org.freedesktop.Notifications',member='Notify'"
        await bus.call(Message(destination="org.freedesktop.DBus", path="/org/freedesktop/DBus",
                               interface="org.freedesktop.DBus.Monitoring", member="BecomeMonitor",
                               signature="asu", body=[[rule], 0]))

        tasks: set = set()

        def handler(msg):
            # luon tra True: dbus-next khong tu gui UnknownMethod (monitor bi cam gui, daemon se dong ket noi)
            if (msg.message_type != MessageType.METHOD_CALL or msg.member != "Notify"
                    or msg.interface != "org.freedesktop.Notifications" or len(msg.body) < 5):
                return True
            try:
                a, s, b = str(msg.body[0]), str(msg.body[3]), str(msg.body[4])
            except Exception:
                return True
            t = asyncio.ensure_future(self._safe(on_note, a, s, b))
            tasks.add(t)
            t.add_done_callback(tasks.discard)
            return True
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

    def __init__(self, link: Link, still_ok: Callable[[Note], bool] | None = None):
        self.link = link
        self.still_ok = still_ok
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

    def purge(self, key: str) -> None:
        self.q = deque(n for n in self.q if n.key != key)

    async def _worker(self):
        while True:
            while self.q:
                n = self.q.popleft()
                if self.still_ok and not n.force and not self.still_ok(n):
                    continue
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
