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
                    "lat": 21.0285, "lon": 105.8542, "city": "Hà Nội", "tempOffset": 0.0, "idleClock": 0}
        self.saved = ["Rung_Suong"]
        self.scan_nets = [{"ssid": "Rung_Suong", "rssi": -58, "open": False}, {"ssid": "Ban_Cong", "rssi": -71, "open": False},
                          {"ssid": "Cafe_Khach", "rssi": -80, "open": True}]
        # kho anh gia (giao thuc img_* cua fw 0.6)
        self.img_items: list[dict] = []   # {file,name,size,frames,data}
        self.img_total = 1_500_000
        self.img_nofs = False
        self.img_no_space = False
        self.img_offset_once_at: int | None = None   # chunk co off nay bi tra loi offset mot lan (dock "quen" chunk truoc)
        self.img_bad_once_at: int | None = None      # chunk co off nay bi bao base64 hong mot lan (rot byte tren UART)
        self.img_die_after_chunks: int | None = None  # rut USB sau khi ack chunk thu n
        self.img_chunks = 0
        self.img_check_format = False
        self.img_next_file = 0
        self.img_up: dict | None = None
        self.img_hang_on_end = False
        self.img_delay = 0.0   # tre tra loi img_chunk (de test thay thanh tien do)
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

    def _img(self, d):
        import base64
        import zlib
        i, cmd = d.get("id"), d.get("cmd")
        err = lambda e, **kw: {"id": i, "ok": False, "err": e, **kw}
        if cmd == "img_begin":
            if self.img_nofs:
                return err("no fs")
            name, size = d.get("name"), d.get("size")
            if not isinstance(name, str) or not 1 <= len(name) <= 40 or not isinstance(size, int) or size < 1:
                return err("bad name")
            if size > 1048576:
                return err("too big")
            if len(self.img_items) >= 32:
                return err("full")
            if self.img_no_space or size > self.img_total - sum(len(x["data"]) for x in self.img_items) - 16384:
                return err("no space")
            self.img_up = {"name": name, "size": size, "crc": d.get("crc"), "buf": bytearray()}
            return {"id": i, "ok": True}
        if cmd == "img_chunk":
            u = self.img_up
            if u is None:
                return err("no upload")
            off = d.get("off")
            if self.img_offset_once_at is not None and off == self.img_offset_once_at:
                self.img_offset_once_at = None
                del u["buf"][max(0, off - 1024):]
                return err("offset", have=len(u["buf"]))
            if off != len(u["buf"]):
                return err("offset", have=len(u["buf"]))
            if self.img_bad_once_at is not None and off == self.img_bad_once_at:
                self.img_bad_once_at = None
                return err("bad value", key="data")
            try:
                raw = base64.b64decode(d.get("data", ""), validate=True)
            except ValueError:
                return err("bad value", key="data")
            if len(raw) > 1024 or len(u["buf"]) + len(raw) > u["size"]:
                return err("too big")
            u["buf"] += raw
            self.img_chunks += 1
            if self.img_die_after_chunks is not None and self.img_chunks >= self.img_die_after_chunks:
                self.loop.call_later(0.02, self.close)
            return {"id": i, "ok": True, "have": len(u["buf"])}
        if cmd == "img_end":
            u = self.img_up
            if u is None:
                return err("no upload")
            self.img_up = None
            buf = bytes(u["buf"])
            if len(buf) != u["size"]:
                return err("size")
            if zlib.crc32(buf) & 0xFFFFFFFF != u["crc"]:
                return err("crc")
            if self.img_check_format and buf[:4] != b"RV1\0":
                return err("format")
            k = self.img_next_file
            self.img_next_file += 1
            frames = int.from_bytes(buf[8:10], "little") if buf[:4] == b"RV1\0" else 1
            self.img_items.append({"file": k, "name": u["name"], "size": len(buf), "frames": frames, "data": buf})
            return {"id": i, "ok": True, "file": k}
        if cmd == "img_abort":
            self.img_up = None
            return {"id": i, "ok": True}
        if cmd == "img_list":
            return {"id": i, "ok": True, "total": self.img_total, "used": sum(len(x["data"]) for x in self.img_items),
                    "items": [{k: x[k] for k in ("file", "name", "size", "frames")} for x in self.img_items]}
        if cmd == "img_del":
            for x in self.img_items:
                if x["file"] == d.get("file"):
                    self.img_items.remove(x)
                    return {"id": i, "ok": True}
            return err("no file")
        if cmd == "img_order":
            fs = d.get("files")
            cur = {x["file"]: x for x in self.img_items}
            if not isinstance(fs, list) or sorted(fs) != sorted(cur):
                return err("order")
            self.img_items = [cur[f] for f in fs]
            return {"id": i, "ok": True}
        return None

    def _reply(self, d):
        i, cmd = d.get("id"), d.get("cmd")
        if isinstance(cmd, str) and cmd.startswith("img_"):
            if cmd == "img_end" and self.img_hang_on_end:
                return
            r = self._img(d)
            if r is not None:
                if cmd == "img_chunk" and self.img_delay:
                    self.loop.call_later(self.img_delay, lambda: self.event(r))
                    return
                return self.event(r)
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
