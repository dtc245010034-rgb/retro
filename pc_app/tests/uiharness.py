"""Backend that + dock gia cho test giao dien: chay trong mot luong rieng (vong asyncio rieng) de Playwright dong bo dung o luong chinh.
Khong bao gio mo dock that: cong la cap pty cua FakeDock."""
import asyncio
import threading
from pathlib import Path

from retro import web as W
from retro.config import AppRule, Config
from retro.link import Link
from retro.notif import Filter, Sender
from fakedock import FakeDock

TOKEN = "t" * 43

GEO_DA = {"results": [
    {"name": "Đà Lạt", "latitude": 11.9404, "longitude": 108.4583, "admin1": "Lâm Đồng", "country": "Việt Nam", "timezone": "Asia/Ho_Chi_Minh"},
    {"name": "Đà Nẵng", "latitude": 16.0678, "longitude": 108.2208, "admin1": "Đà Nẵng", "country": "Việt Nam", "timezone": "Asia/Ho_Chi_Minh"},
    {"name": "Đà Bắc", "latitude": 20.8833, "longitude": 105.25, "admin1": "Hòa Bình", "country": "Việt Nam", "timezone": "Asia/Ho_Chi_Minh"},
    {"name": "Đắk Lắk", "latitude": 12.71, "longitude": 108.2378, "admin1": "", "country": "Việt Nam", "timezone": "Asia/Ho_Chi_Minh"}]}


class Harness:
    def __init__(self, cfg_dir: Path, apps: dict[str, AppRule] | None = None):
        self.cfg_dir = Path(cfg_dir)
        self.apps = apps if apps is not None else {
            "Discord": AppRule(True, True, False), "Thư điện tử": AppRule(True, False, False),
            "Telegram": AppRule(False, True, False), "Lịch": AppRule(False, True, False),
            "Ứng dụng học tập trực tuyến của trường": AppRule(False, True, False)}
        self.loop = asyncio.new_event_loop()
        self.thread = threading.Thread(target=self.loop.run_forever, daemon=True)
        self.geo_queries: list[str] = []

    def start(self) -> str:
        self.thread.start()
        return self.call(self._start())

    def call(self, coro, timeout=15):
        return asyncio.run_coroutine_threadsafe(coro, self.loop).result(timeout)

    async def _start(self) -> str:
        async def fake_geo(url):
            self.geo_queries.append(url)
            return GEO_DA
        import retro.apps
        self._old_geo, W._geo_fetch = W._geo_fetch, fake_geo
        self._old_inst, retro.apps.installed_apps = retro.apps.installed_apps, lambda: [
            (n, n) for n in ("Firefox", "Thunderbird", "Telegram", "Zalo", "Slack", "Spotify", "VLC", "Trình đọc sách")]
        self.dock = FakeDock(boot_delay=0.1, rich=True)
        self.link = Link(lambda: self.dock.path)
        self.task = asyncio.create_task(self.link.run())
        for _ in range(250):
            if self.link.connected:
                break
            await asyncio.sleep(0.02)
        assert self.link.connected
        self.cfg = Config.load(self.cfg_dir / "config.json")
        self.cfg.apps.update(self.apps)
        self.filt = Filter(self.cfg)
        self.sender = Sender(self.link, self.filt.allows)
        self.runner, port = await W.start_server(W.make_app(self.link, self.cfg, TOKEN, self.filt, self.sender))
        return f"http://127.0.0.1:{port}/?t={TOKEN}"

    def close_dock(self):
        self.call(self._close_dock())

    async def _close_dock(self):
        self.dock.close()

    def received(self, cmd: str) -> list[dict]:
        return [d for d in list(self.dock.received) if d.get("cmd") == cmd]

    def stop(self):
        async def _stop():
            await self.sender.close()
            await self.runner.cleanup()
            self.task.cancel()
            try:
                await self.task
            except asyncio.CancelledError:
                pass
            self.dock.close()
            W._geo_fetch = self._old_geo
            import retro.apps
            retro.apps.installed_apps = self._old_inst
        self.call(_stop())
        self.loop.call_soon_threadsafe(self.loop.stop)
        self.thread.join(5)
