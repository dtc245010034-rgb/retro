import subprocess
import sys
from pathlib import Path

import aiohttp
import pytest

from retro import autostart
from retro.autostart import APP_DIR, InstanceLock
from retro.config import Config
from retro.link import Link
from retro.web import make_app, start_server

TOKEN = "tok" * 12


@pytest.fixture
def home(tmp_path, monkeypatch):
    monkeypatch.setenv("HOME", str(tmp_path))
    assert Path.home() == tmp_path
    return tmp_path


def test_bat_tao_desktop_tat_xoa(home):
    f = home / ".config" / "autostart" / "retro.desktop"
    assert not autostart.is_enabled()
    autostart.set_enabled(True)
    assert autostart.is_enabled() and f.is_file()
    txt = f.read_text(encoding="utf-8")
    assert f"Exec={APP_DIR}/run.sh --no-browser\n" in txt
    assert (APP_DIR / "run.sh").is_absolute()
    assert "Type=Application" in txt
    autostart.set_enabled(True)  # bat lai khong loi
    autostart.set_enabled(False)
    assert not f.exists()
    autostart.set_enabled(False)  # tat khi chua co khong loi


def test_exec_thoat_duong_dan_co_khoang_trang():
    t = autostart.desktop_text(Path("/tmp/a b/run.sh"), "--no-browser")
    assert 'Exec="/tmp/a b/run.sh" --no-browser\n' in t


def test_khoa_ban_thu_hai(home):
    a, b = InstanceLock(), InstanceLock()
    assert a.acquire()
    assert not b.acquire()
    a.publish(1234, "abc")
    assert b.read_running() == (1234, "abc")
    d = home / ".config" / "retro"
    assert (d / "lock").stat().st_mode & 0o777 == 0o600
    assert (d / "running").stat().st_mode & 0o777 == 0o600
    assert not (d / "running.tmp").exists()
    import os
    os.close(a.fd)  # nha khoa
    assert b.acquire()


def test_ban_thu_hai_thoat_ma_0(home):
    a = InstanceLock()
    assert a.acquire()
    a.publish(4321, "tk-secret-9f8e7d6c5b4a")
    env = {"HOME": str(home), "PATH": "/usr/bin:/bin"}
    r = subprocess.run([sys.executable, "-m", "retro", "--no-browser"], cwd=APP_DIR, env=env,
                       capture_output=True, text=True, timeout=30)
    assert r.returncode == 0
    assert "đang chạy" in r.stdout and "127.0.0.1:4321" in r.stdout
    assert "tk-secret" not in r.stdout  # khong in ma dang nhap


async def _srv(tmp_path):
    link = Link(lambda: None)
    app = make_app(link, Config.load(tmp_path / "c.json"), TOKEN)
    return await start_server(app)


async def test_api_autostart(home, tmp_path):
    runner, port = await _srv(tmp_path)
    base = f"http://127.0.0.1:{port}"
    try:
        async with aiohttp.ClientSession() as s:  # khong cookie: 403, khong tao file
            async with s.post(base + "/api/autostart", json={"on": True}) as r:
                assert r.status == 403
        assert not autostart.is_enabled()
        async with aiohttp.ClientSession(cookie_jar=aiohttp.CookieJar(unsafe=True)) as s:
            async with s.get(base + "/?t=" + TOKEN, allow_redirects=False) as r:
                assert r.status == 302
            async with s.get(base + "/api/autostart") as r:
                assert (await r.json())["on"] is False
            async with s.post(base + "/api/autostart", json={"on": True}) as r:
                assert r.status == 200 and (await r.json())["on"] is True
            assert autostart.is_enabled()
            for bad in ({"on": 1}, {"on": True, "x": 1}, {}):
                async with s.post(base + "/api/autostart", json=bad) as r:
                    assert r.status == 400
            async with s.post(base + "/api/autostart", json={"on": True},
                              headers={"Origin": "http://evil.example"}) as r:
                assert r.status == 403
            async with s.post(base + "/api/autostart", json={"on": False}) as r:
                assert (await r.json())["on"] is False
            assert not autostart.is_enabled()
    finally:
        await runner.cleanup()


async def test_ma_dang_nhap_xoay(tmp_path):
    seq = iter(["t2", "t3", "t4"])
    link = Link(lambda: None)
    runner, port = await start_server(make_app(link, Config.load(tmp_path / "c.json"), TOKEN, rotate=lambda: next(seq)))
    base = f"http://127.0.0.1:{port}"
    try:
        for t, code in ((TOKEN, 302), (TOKEN, 403), ("t2", 302), ("t2", 403), ("t3", 302)):
            async with aiohttp.ClientSession() as s:
                async with s.get(f"{base}/?t={t}", allow_redirects=False) as r:
                    assert r.status == code, t
    finally:
        await runner.cleanup()


def test_khoa_cu_bi_xoa_va_chmod(home):
    d = home / ".config" / "retro"
    d.mkdir(parents=True)
    (d / "lock").write_text("1 cu\n")
    (d / "lock").chmod(0o644)
    (d / "running").write_text("9999 matcu\n")
    a, b = InstanceLock(), InstanceLock()
    assert a.acquire()
    assert (d / "lock").stat().st_mode & 0o777 == 0o600
    assert b.read_running() is None  # trang thai cu da bi xoa ngay sau khi lay khoa
    a.publish(5, "moi")
    a.publish(6, "moi2")  # ghi de nguyen tu
    assert b.read_running() == (6, "moi2")


def test_publish_loi_khong_de_file_hong(home, monkeypatch):
    a = InstanceLock()
    assert a.acquire()
    a.publish(5, "ok")
    monkeypatch.setattr("os.replace", lambda *x: (_ for _ in ()).throw(OSError("day dia")))
    with pytest.raises(OSError):
        a.publish(6, "hong")
    assert a.read_running() == (5, "ok")
    assert not a.state.with_name("running.tmp").exists()


@pytest.mark.parametrize("path,exec_", [
    ("/opt/retro/run.sh", "/opt/retro/run.sh"),
    ("/tmp/a b/run.sh", '"/tmp/a b/run.sh"'),
    ("/tmp/a(b)/run.sh", '"/tmp/a(b)/run.sh"'),
    ("/tmp/a&b;c/run.sh", '"/tmp/a&b;c/run.sh"'),
    ("/tmp/100%/run.sh", "/tmp/100%%/run.sh"),
    ("/tmp/a b%/run.sh", '"/tmp/a b%%/run.sh"'),
    ('/tmp/q"$x`y/run.sh', '"/tmp/q\\\\"\\\\$x\\\\`y/run.sh"'),
    ("/tmp/b\\s/run.sh", '"/tmp/b\\\\\\\\s/run.sh"'),
])
def test_exec_quote(path, exec_):
    assert autostart.exec_quote(path) == exec_


def test_launcher_dung_helper():
    r = subprocess.run([sys.executable, "-m", "retro.autostart", "launcher"], cwd=APP_DIR,
                       capture_output=True, text=True, timeout=30)
    assert r.returncode == 0
    assert r.stdout == autostart.desktop_text(APP_DIR / "run.sh", autostart=False)
    assert "Categories=Utility;" in r.stdout and "--no-browser" not in r.stdout
