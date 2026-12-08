"""Dock gia qua cap pty, tra loi nhu fw 0.5 (du de test Link/web)."""
import asyncio
import json
import os
import tty


class FakeDock:
    def __init__(self, boot_delay: float | None = 0.2, ignore_hello_cmd=False, rich=False, garbage=b"ESP-ROM:esp32c3-api1-20210207\r\nrst:0x1 (POWERON),boot:0xc\r\n"):
        self.master, self.slave = os.openpty()
        tty.setraw(self.slave)  # khong echo, khong doi \n
        self.path = os.ttyname(self.slave)
        self.garbage, self.boot_delay = garbage, boot_delay
        self.rx = b""
        self.received: list[dict] = []   # lenh nhan duoc, theo thu tu
        self.hello_sent = False
        self.cmd_before_hello: list[dict] = []
        self.hang_on: str | None = None   # lenh nay khong duoc tra loi
        self.closed = False
        self.rich = rich  # status day du nhu fw 0.5 va luu set/wifi (cho test giao dien)
        self.cfg = {"brightness": 190, "theme": 0, "clock": 0, "idleSec": 60, "sound": True, "wifi": True,
                    "lat": 21.0285, "lon": 105.8542, "city": "Hà Nội", "tempOffset": 0.0}
        self.saved = ["Rung_Suong"]
        self.scan_nets = [{"ssid": "Rung_Suong", "rssi": -58, "open": False}, {"ssid": "Ban_Cong", "rssi": -71, "open": False},
                          {"ssid": "Cafe_Khach", "rssi": -80, "open": True}]
        self.loop = asyncio.get_running_loop()
        self.loop.add_reader(self.master, self._readable)
        self.ignore_hello_cmd = ignore_hello_cmd  # chip dang khoi dong: lenh hello bi mat
        if boot_delay is not None:
            self.loop.call_later(boot_delay, self._boot)

    def _boot(self):
        if self.closed:
            return
        self.write(self.garbage + b'{"evt":"hello","device":"retro","fw":"0.5"}\n')
        self.hello_sent = True

    def reboot(self):
        """Dock khoi dong lai giua phien (cong van noi)."""
        self.hello_sent = False
        self._boot()

    def write(self, b: bytes):
        if not self.closed:
            os.write(self.master, b)

    def event(self, d: dict):
        self.write((json.dumps(d) + "\n").encode())

    def _readable(self):
        try:
            data = os.read(self.master, 4096)
        except OSError:
            return
        self.rx += data
        while b"\n" in self.rx:
            line, self.rx = self.rx.split(b"\n", 1)
            try:
                d = json.loads(line)
            except ValueError:
                continue
            if not self.hello_sent:
                self.cmd_before_hello.append(d)
            self.received.append(d)
            if d.get("cmd") == "hello" and self.ignore_hello_cmd:
                continue
            if d.get("cmd") != self.hang_on or self.hang_on is None:
                self._reply(d)

    def _reply_rich(self, d):
        import time
        i, cmd = d.get("id"), d.get("cmd")
        if cmd == "set":
            for k, v in d.items():
                if k in self.cfg:
                    self.cfg[k] = v
            return {"id": i, "ok": True}
        if cmd == "status":
            return {"id": i, "ok": True, "temp": 27.1, "tempRaw": 27.1, "hum": 62, "page": "home", "idle": False, "notes": 2, "unread": 2,
                    "cfg": dict(self.cfg), "heap": 217000, "up": 8040, "epoch": int(time.time()),
                    "wx": {"valid": True, "temp": 29, "desc": "Mây rải rác", "city": self.cfg["city"], "updated": "09:30"},
                    "wifi": {"state": "connected", "ssid": "Rung_Suong", "ip": "192.168.1.42", "rssi": -58, "err": "none", "reason": 0}}
        if cmd == "wifi_list":
            return {"id": i, "ok": True, "nets": list(self.saved)}
        if cmd == "wifi_add":
            if d["ssid"] not in self.saved:
                self.saved.append(d["ssid"])
            return {"id": i, "ok": True}
        if cmd == "wifi_forget":
            if d["ssid"] in self.saved:
                self.saved.remove(d["ssid"])
            return {"id": i, "ok": True}
        if cmd == "wifi_scan":
            self.loop.call_later(0.3, lambda: self.event({"evt": "scan", "nets": self.scan_nets}))
            return {"id": i, "ok": True}
        return None

    def _reply(self, d):
        i, cmd = d.get("id"), d.get("cmd")
        if self.rich:
            r = self._reply_rich(d)
            if r is not None:
                return self.event(r)
        if cmd == "set" and d.get("theme") == "bad":
            r = {"id": i, "ok": False, "err": "bad value", "key": "theme"}
        elif cmd == "set" and "tag" in d:
            r = {"id": i, "ok": True, "tag": d["tag"]}
        elif cmd == "status":
            r = {"id": i, "ok": True, "fw": "0.5", "wifi": "up"}
        elif cmd == "wifi_list":
            r = {"id": i, "ok": True, "nets": []}
        else:
            r = {"id": i, "ok": True}
        self.event(r)

    def close(self):
        if self.closed:
            return
        self.closed = True
        self.loop.remove_reader(self.master)
        os.close(self.master)  # slave nhan HUP/EIO: gia lap rut USB
        os.close(self.slave)
