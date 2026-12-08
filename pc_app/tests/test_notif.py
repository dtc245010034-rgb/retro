import asyncio
import os
import shutil
import subprocess
import sys
import unicodedata
from pathlib import Path

import pytest

from retro.config import AppRule, Config
from retro.link import LinkDown
from retro.notif import Filter, Note, NotifyMonitor, Sender, app_key


def mk(tmp_path):
    return Filter(Config.load(tmp_path / "c.json"))


def test_unknown_app_off(tmp_path):
    f = mk(tmp_path)
    assert f.decide("Telegram", "s", "b") is None
    r = f.cfg.apps["Telegram"]
    assert (r.enabled, r.added_by_user) == (False, False)
    r.enabled = True
    n = f.decide("Telegram", "s", "b")
    assert n and n.app == "Telegram" and n.sound
    assert f.decide("telegram", "s", "b")  # cung app
    assert len(f.cfg.apps) == 1


def test_nfd_matches_nfc(tmp_path):
    f = mk(tmp_path)
    nfc = "Tiếng Việt"
    f.cfg.apps[nfc] = AppRule(True, True, True)
    assert f.decide(unicodedata.normalize("NFD", nfc), "s", "b")
    assert len(f.cfg.apps) == 1


def test_empty_app(tmp_path):
    f = mk(tmp_path)
    assert f.decide("", "s", "b") is None
    assert app_key("") == "" and "" in f.cfg.apps and not f.cfg.apps[""].enabled


def test_user_added_and_mute(tmp_path):
    f = mk(tmp_path)
    f.cfg.apps["Zalo"] = AppRule(True, True, True)
    assert f.decide("Zalo", "s", "b").sound
    f.cfg.apps["Zalo"].sound = False
    assert f.decide("Zalo", "s", "b").sound is False


def test_body_clean_and_cut(tmp_path):
    f = mk(tmp_path)
    f.cfg.apps["A"] = AppRule(True, True, False)
    assert f.decide("A", "s", "<b>Hoa</b> &amp; <a href='x'>Lan</a>").body == "Hoa & Lan"
    n = f.decide("A", "s" * 500, "ế" * 1667)
    assert len(n.body.encode()) <= 1024 and len(n.sender.encode()) <= 64
    n.body.encode("utf-8")


def test_on_new_called_once(tmp_path):
    f = mk(tmp_path)
    got = []
    f.on_new = got.append
    f.decide("X", "", ""); f.decide("x", "", "")
    assert got == ["X"]


class SlowLink:
    def __init__(self, fail_first=False):
        self.sent = []
        self.fail_first = fail_first

    async def cmd(self, cmd, timeout=3.0, **kw):
        await asyncio.sleep(0.1)
        if self.fail_first and not self.sent:
            self.sent.append(None)
            raise LinkDown("x")
        self.sent.append(kw["body"])
        return {"ok": True}


async def test_sender_queue():
    link = SlowLink()
    s = Sender(link)
    for i in range(50):
        s.submit(Note("A", "s", str(i), True))
        assert len(s.q) <= 20
    await asyncio.sleep(2.6)
    await s.close()
    got = [int(x) for x in link.sent]
    assert got == list(range(30, 50))  # 30 cai cu bi bo, thu tu giu nguyen


async def test_sender_linkdown_swallowed():
    link = SlowLink(fail_first=True)
    s = Sender(link)
    s.submit(Note("A", "s", "1", True))
    s.submit(Note("A", "s", "2", True))
    await asyncio.sleep(0.5)
    await s.close()
    assert link.sent == [None, "2"]


async def test_disable_purges_queue(tmp_path):
    f = mk(tmp_path)
    f.cfg.apps["A"] = AppRule(True, True, True)
    link = SlowLink()
    s = Sender(link, f.allows)
    for i in range(5):
        s.submit(f.decide("A", "s", str(i)))
    f.cfg.apps["A"].enabled = False
    s.purge("A")
    await asyncio.sleep(0.5)
    await s.close()
    assert link.sent == []


async def test_recheck_at_send(tmp_path):
    f = mk(tmp_path)
    f.cfg.apps["A"] = AppRule(True, True, True)
    link = SlowLink()
    s = Sender(link, f.allows)
    for i in range(5):
        s.submit(f.decide("A", "s", str(i)))
    f.cfg.apps["A"].enabled = False  # khong purge: worker phai tu kiem lai
    await asyncio.sleep(0.5)
    await s.close()
    assert link.sent == []


def test_cap_auto_apps(tmp_path):
    f = mk(tmp_path)
    f.cfg.apps["Mine"] = AppRule(True, True, True)
    f.cfg.apps["On"] = AppRule(True, True, False)
    for i in range(300):
        f.decide(f"app{i}", "", "")
    assert len([k for k in f.cfg.apps if k.startswith("app")]) <= 200
    assert "Mine" in f.cfg.apps and "On" in f.cfg.apps
    assert "app0" not in f.cfg.apps and "app299" in f.cfg.apps
    n = f.decide("x" * 500, "", "")
    assert n is None and all(len(k.encode()) <= 64 for k in f.cfg.apps)


def test_frame_fits(tmp_path):
    import json
    from retro.link import MAX_FRAME
    f = mk(tmp_path)
    f.cfg.apps["A"] = AppRule(True, True, True)
    n = f.decide("A", "s", '"\n' * 600)
    line = json.dumps(dict(id=99999999, cmd="notify", app=n.app, sender=n.sender, body=n.body, beep=n.sound),
                      ensure_ascii=False).encode() + b"\n"
    assert n.body and len(line) <= MAX_FRAME


def test_strip_tags():
    import time
    from retro.notif import clean_body
    t = time.perf_counter()
    clean_body("<" * 30000)
    assert time.perf_counter() - t < 0.05
    assert clean_body('<a href="x>y">link</a> ok') == "link ok"
    assert clean_body("a < b and c > d") == "a < b and c > d"
    assert clean_body("<b>unclosed") == "unclosed" or "unclosed" in clean_body("<b>unclosed")
    assert clean_body("x&#x1b;y") == "xy"


def test_saves_new_app_unless_corrupt(tmp_path):
    p = tmp_path / "c.json"
    f = Filter(Config.load(p))
    f.decide("Telegram", "", "")
    assert "Telegram" in p.read_text()
    q = tmp_path / "bad.json"
    q.write_text("{rac")
    g = Filter(Config.load(q))
    g.decide("Telegram", "", "")
    assert q.read_text() == "{rac"


@pytest.mark.parametrize("raw", [
    b'{"apps": {"A": {"enabled": true, "sound": "x"}, "B": {"enabled": true, "sound": true}}}',
    b'{"apps": [1, 2]}',
    b'{"apps": {}, "bg": 5}',
    b'{"apps": {}, "port_override": 5}',
    b"[" * 100000,
])
def test_partly_bad_config_not_overwritten(tmp_path, raw):
    p = tmp_path / "c.json"
    p.write_bytes(raw)
    cfg = Config.load(p)
    assert cfg.corrupt
    Filter(cfg).decide("New", "s", "b")
    assert p.read_bytes() == raw


@pytest.mark.dbus
@pytest.mark.skipif(not shutil.which("dbus-run-session") or not shutil.which("notify-send"), reason="khong co dbus-run-session")
def test_dbus_real(tmp_path):
    script = Path(__file__).with_name("dbus_child.py")
    home = tmp_path / "home"
    (home / ".config" / "retro").mkdir(parents=True)
    env = {**os.environ, "HOME": str(home), "PYTHONPATH": str(Path(__file__).parents[1])}
    env.pop("DBUS_SESSION_BUS_ADDRESS", None)
    r = subprocess.run(["dbus-run-session", "--", sys.executable, str(script)], env=env,
                       capture_output=True, text=True, timeout=30)
    assert r.returncode == 0, r.stdout + r.stderr
    files = sorted(p.name for p in (home / ".config" / "retro").rglob("*") if p.is_file())
    assert files == ["config.json"]
    assert "Nội dung" not in (home / ".config" / "retro" / "config.json").read_text(encoding="utf-8")
    assert "Nội dung" not in r.stderr


def test_strip_unclosed_quote_is_linear():
    import time
    from retro.notif import clean_body
    t = time.perf_counter()
    clean_body('<a""' * 2047 + '"')
    assert time.perf_counter() - t < 0.05
