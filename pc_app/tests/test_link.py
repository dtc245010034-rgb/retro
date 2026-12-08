import asyncio
import time

import pytest

from retro.link import DockError, Link, LinkDown
from fakedock import FakeDock


async def wait_for(pred, t=5.0):
    end = time.time() + t
    while time.time() < end:
        if pred():
            return
        await asyncio.sleep(0.02)
    raise AssertionError("het gio cho dieu kien")


@pytest.fixture
async def env():
    box = {"dock": FakeDock()}
    link = Link(lambda: box["dock"].path if box["dock"] else None)
    events = []
    link.on_event(events.append)
    task = asyncio.create_task(link.run())
    await wait_for(lambda: link.connected)
    yield box, link, events
    task.cancel()
    try:
        await task
    except asyncio.CancelledError:
        pass
    if box["dock"]:
        box["dock"].close()


async def test_status(env):
    box, link, _ = env
    r = await link.cmd("status")
    assert r["ok"] and r["fw"] == "0.5"


async def test_hello_then_time(env):
    box, link, _ = env
    d = box["dock"]
    assert d.cmd_before_hello == []
    t = [x for x in d.received if x["cmd"] == "time"]
    assert len(t) == 1 and abs(t[0]["epoch"] - time.time()) <= 1


@pytest.mark.parametrize("boot_delay", [0.2, 1.5])  # hello toi truoc / sau khi Link mo cong
async def test_link_loss_and_reconnect(env, boot_delay):
    box, link, events = env
    box["dock"].hang_on = "status"
    t = asyncio.create_task(link.cmd("status", timeout=5))
    await wait_for(lambda: any(r["cmd"] == "status" for r in box["dock"].received))
    box["dock"].close()
    box["dock"] = None
    with pytest.raises(LinkDown):
        await t
    await wait_for(lambda: not link.connected, 2)
    assert {"evt": "link", "up": False} in events
    n = sum(1 for e in events if e == {"evt": "link", "up": True})
    box["dock"] = FakeDock(boot_delay=boot_delay)
    await wait_for(lambda: link.connected, 5)
    assert sum(1 for e in events if e == {"evt": "link", "up": True}) == n + 1
    assert (await link.cmd("status"))["ok"]


async def test_cmd_when_down():
    link = Link(lambda: None)
    with pytest.raises(LinkDown):
        await link.cmd("status")


async def test_200_commands(env):
    _, link, _ = env
    rs = await asyncio.gather(*[link.cmd("status") for _ in range(200)])
    assert len(rs) == 200 and all(r["ok"] for r in rs)
    ids = [r["id"] for r in rs]
    assert len(set(ids)) == 200


async def test_dock_error(env):
    _, link, _ = env
    with pytest.raises(DockError) as e:
        await link.cmd("set", theme="bad")
    assert e.value.key == "theme"


async def test_events_forwarded(env):
    box, link, events = env
    box["dock"].event({"evt": "wifi", "state": "up", "reason": 0})
    await wait_for(lambda: any(e.get("evt") == "wifi" for e in events))
