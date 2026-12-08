"""Chay trong dbus-run-session: Monitor + Filter + notify-send; thoat 0 neu nhan dung."""
import asyncio
import sys
from pathlib import Path

from retro.config import Config
from retro.notif import Filter, NotifyMonitor


async def main():
    cfg = Config.load(Path.home() / ".config" / "retro" / "config.json")
    cfg.apps["ThuRetro"] = __import__("retro.config", fromlist=["AppRule"]).AppRule(True, True, True)
    cfg.save()
    f = Filter(cfg)
    got = asyncio.Queue()

    async def on_note(a, s, b):
        await got.put((a, s, b, f.decide(a, s, b)))
    mon = asyncio.create_task(NotifyMonitor().run(on_note))
    await asyncio.sleep(1.0)
    p = await asyncio.create_subprocess_exec("notify-send", "-a", "ThuRetro", "Tiêu đề", "Nội dung")
    await p.wait()
    a, s, b, n = await asyncio.wait_for(got.get(), 5)
    assert (a, s, b) == ("ThuRetro", "Tiêu đề", "Nội dung"), (a,)
    assert n and n.body == "Nội dung"
    cfg.save()
    mon.cancel()

asyncio.run(main())
