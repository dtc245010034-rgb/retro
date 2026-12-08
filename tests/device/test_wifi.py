"""Test Wi-Fi tren board that (Task 7). Chay: pytest -v tests/device/test_wifi.py
Can: dock cam USB, da nap firmware co Wi-Fi. Khong chua mat khau that: chi dung mang gia khong ton tai,
mat khau gia "matkhau-gia-123" (khong co mang that nao co ten nay). Test don dep mang gia sau khi chay.
Tuy chon: RETRO_WIFI_SSID (ten mang that, mang mo hoac da luu san) de kiem tra noi duoc.
"""
import os
import time

import pytest

FAKE = "retro-test-khong-ton-tai"
FAKE_PASS = "matkhau-gia-123"


@pytest.fixture(autouse=True)
def clean(dock):
    yield
    dock.cmd("wifi_forget", ssid=FAKE)
    dock.cmd("set", wifi=True)


def test_add_list_forget_never_leaks_password(dock):
    r = dock.cmd("wifi_add", ssid=FAKE, **{"pass": FAKE_PASS})
    assert r["ok"] is True and FAKE_PASS not in str(dock.log[-1])
    r = dock.cmd("wifi_list")
    assert FAKE in r["nets"] and FAKE_PASS not in str(dock.log[-1])
    st = dock.cmd("status")
    assert FAKE_PASS not in str(dock.log[-1]) and "wifi" in st
    assert dock.cmd("wifi_forget", ssid=FAKE)["ok"] is True
    assert FAKE not in dock.cmd("wifi_list")["nets"]


def test_bad_args(dock):
    assert dock.cmd("wifi_add")["ok"] is False
    assert dock.cmd("wifi_add", ssid=FAKE, **{"pass": "ngan"})["ok"] is False
    assert dock.cmd("wifi_add", ssid="x" * 33)["ok"] is False


def test_fake_network_is_not_found_and_not_badpass(dock):
    dock.cmd("wifi_add", ssid=FAKE, **{"pass": FAKE_PASS})
    # Hoi trang thai dinh ky: neu dock da luu mang khac (cung dang thu) thi co the khong co su kien moi.
    end = time.time() + 60
    while time.time() < end and dock.cmd("status")["wifi"]["state"] not in ("failed", "connected"):
        time.sleep(2)
    st = dock.cmd("status")["wifi"]
    # Da luu mang that (vd. Dog) thi dock co the noi mang do; dieu can kiem la mang gia khong bao gio bi bao sai mat khau.
    assert st["state"] in ("failed", "connected") and st["err"] != "badpass"
    assert dock.cmd("status")["minHeap"] >= 40 * 1024


def test_scan_returns_event(dock):
    assert dock.cmd("wifi_scan")["ok"] is True
    ev = dock.wait_json(lambda d: d.get("evt") == "scan", 20.0)
    assert isinstance(ev["nets"], list)
    for n in ev["nets"]:
        assert set(n) == {"ssid", "rssi", "open"}


def test_switch_off_and_on(dock):
    r = dock.cmd("set", wifi=False)
    assert r["cfg"]["wifi"] is False
    assert dock.cmd("status")["wifi"]["state"] == "off"
    r = dock.cmd("set", wifi=True)
    assert r["cfg"]["wifi"] is True


@pytest.mark.skipif(not os.environ.get("RETRO_WIFI_SSID"), reason="dat RETRO_WIFI_SSID (mang da luu tren dock)")
def test_real_network_connects(dock):
    ssid = os.environ["RETRO_WIFI_SSID"]
    assert ssid in dock.cmd("wifi_list")["nets"]
    end = time.time() + 40
    while time.time() < end:
        st = dock.cmd("status")["wifi"]
        if st["state"] == "connected":
            assert st["ssid"] == ssid and st["ip"] and st["rssi"] < 0
            # Thoi tiet hop le trong 60 s, gio NTP lech may tinh khong qua 2 s, heap van du sau HTTPS
            end2 = time.time() + 60
            s = dock.cmd("status")
            while time.time() < end2 and not (s["wx"]["valid"] and s["epoch"]):
                time.sleep(3)
                s = dock.cmd("status")
            assert s["wx"]["valid"], s["wx"]
            assert s["epoch"] and abs(s["epoch"] - time.time()) <= 2, (s["epoch"], time.time())
            print("\nthoi tiet:", s["wx"], "minHeap", s["minHeap"], "fetchStack", s["fetchStack"])
            assert s["minHeap"] >= 40 * 1024  # con du heap sau khi noi Wi-Fi va lay thoi tiet
            return
        time.sleep(2)
    pytest.fail("khong noi duoc mang %s: %r" % (ssid, dock.cmd("status")["wifi"]))
