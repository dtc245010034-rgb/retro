"""Dock gia qua cap pty, tra loi nhu fw 0.5 (du de test Link/web)."""
import asyncio
import json
import os
import tty


class FakeDock:
    def __init__(self, boot_delay: float | None = 0.2, ignore_hello_cmd=False, garbage=b"ESP-ROM:esp32c3-api1-20210207\r\nrst:0x1 (POWERON),boot:0xc\r\n"):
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

    def _reply(self, d):
        i, cmd = d.get("id"), d.get("cmd")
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
