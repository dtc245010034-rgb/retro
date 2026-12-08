import asyncio
import time

import pytest

from retro.link import CmdTimeout, DockError, Link, LinkDown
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
    rs = await asyncio.gather(*[link.cmd("set", tag=n) for n in range(200)])
    assert [r["tag"] for r in rs] == list(range(200))  # moi nguoi goi nhan dung tra loi cua minh
    assert len({r["id"] for r in rs}) == 200


async def test_cmd_timeout_is_not_link_down(env):
    box, link, events = env
    box["dock"].hang_on = "status"
    with pytest.raises(CmdTimeout):
        await link.cmd("status", timeout=0.3)
    assert link.connected and {"evt": "link", "up": False} not in events
    box["dock"].hang_on = None
    assert (await link.cmd("status"))["ok"]


async def test_frame_too_long_not_sent(env):
    box, link, _ = env
    n = len(box["dock"].received)
    with pytest.raises(ValueError):
        await link.cmd("notify", body="x" * 3000)
    await asyncio.sleep(0.1)
    assert len(box["dock"].received) == n


async def test_mid_session_hello_resyncs_time(env):
    box, link, events = env
    d = box["dock"]
    d.hang_on = "status"
    t = asyncio.create_task(link.cmd("status", timeout=5))
    await wait_for(lambda: any(r["cmd"] == "status" for r in d.received))
    d.reboot()
    with pytest.raises(CmdTimeout):
        await t
    await wait_for(lambda: sum(1 for r in d.received if r["cmd"] == "time") == 2)
    assert {"evt": "dock_reboot"} in events
    assert link.connected


async def test_dock_error(env):
    _, link, _ = env
    with pytest.raises(DockError) as e:
        await link.cmd("set", theme="bad")
    assert e.value.key == "theme"


async def test_events_forwarded(env):
    box, link, events = env
    box["dock"].event({"evt": "wifi", "state": "up", "reason": 0})
    await wait_for(lambda: any(e.get("evt") == "wifi" for e in events))


async def _run(dock):
    link = Link(lambda: dock.path)
    events = []
    link.on_event(events.append)
    return link, events, asyncio.create_task(link.run())


async def _stop(task, dock):
    task.cancel()
    try:
        await task
    except asyncio.CancelledError:
        pass
    dock.close()


async def test_ready_hello_before_probe():
    dock = FakeDock(boot_delay=0.3)
    link, events, task = await _run(dock)
    try:
        await wait_for(lambda: link.connected, 3)
        assert not any(r["cmd"] == "hello" for r in dock.received)
        assert dock.cmd_before_hello == []
    finally:
        await _stop(task, dock)


async def test_ready_hello_after_probe_single_session():
    dock = FakeDock(boot_delay=3.0, ignore_hello_cmd=True)  # probe luc 1.5 s bi mat, hello toi luc 3 s
    link, events, task = await _run(dock)
    try:
        await wait_for(lambda: link.connected, 5.5)
        assert any(r["cmd"] == "hello" for r in dock.received)
        assert sum(1 for r in dock.received if r["cmd"] == "time") == 1
        assert {"evt": "link", "up": False} not in events  # khong dong/mo lai cong
    finally:
        await _stop(task, dock)


async def test_ready_no_hello_probe_answered():
    dock = FakeDock(boot_delay=None)
    link, events, task = await _run(dock)
    try:
        await wait_for(lambda: link.connected, 3.5)
        cmds = [r["cmd"] for r in dock.received]
        assert cmds[:2] == ["hello", "time"]
    finally:
        await _stop(task, dock)
