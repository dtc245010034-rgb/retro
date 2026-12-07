"""Cong USB cho test tren board. Bien moi truong:
RETRO_PORT  cong cua dock (mac dinh /dev/ttyACM0; Windows: COM5...)
RETRO_BAUD  toc do (mac dinh 921600, khop firmware 0.4)
RETRO_NO_RESET=1  khong reset board qua RTS/DTR (cong khong co mach tu nap, hoac gia lap); bo cac test can reset
"""
import json
import os
import time

import pytest

serial = pytest.importorskip("serial", reason="can pyserial: pip install pyserial")

PORT = os.environ.get("RETRO_PORT", "/dev/ttyACM0")
BAUD = int(os.environ.get("RETRO_BAUD", "921600"))
NO_RESET = os.environ.get("RETRO_NO_RESET") == "1"
needs_reset = pytest.mark.skipif(NO_RESET, reason="RETRO_NO_RESET=1")


class Dock:
    def __init__(self, ser):
        self.ser = ser
        self.next_id = 1000
        self.rx = b""
        self.log = []  # moi dong nhan duoc, de in khi test hong

    def readline(self, timeout):
        # Doc theo khoi: pyserial readline() doc tung byte, cham den muc CH343 nghen va lam rot byte chieu vao dock.
        end = time.time() + timeout
        while b"\n" not in self.rx:
            if time.time() >= end:
                return None
            self.rx += self.ser.read(max(1, self.ser.in_waiting))
        line, self.rx = self.rx.split(b"\n", 1)
        s = line.decode("utf-8", "replace").strip()
        self.log.append(s)
        return s

    def wait_json(self, pred, timeout=3.0):
        """Doc den khi gap dong JSON thoa pred. Bo qua dong log khac (vd. ROM boot)."""
        end = time.time() + timeout
        while time.time() < end:
            s = self.readline(end - time.time())
            if s is None:
                break
            i = s.find("{")
            if i < 0:
                continue
            s = s[i:]
            try:
                d = json.loads(s)
            except ValueError:
                continue
            if pred(d):
                return d
        raise AssertionError("khong thay tra loi; cac dong cuoi: %r" % self.log[-8:])

    def send_raw(self, data: bytes):
        self.ser.write(data)
        self.ser.flush()

    def cmd(self, cmd, timeout=3.0, **kw):
        self.next_id += 1
        i = self.next_id
        self.send_raw((json.dumps(dict(id=i, cmd=cmd, **kw), ensure_ascii=False) + "\n").encode())
        return self.wait_json(lambda d: d.get("id") == i, timeout)

    def reset(self):
        """Reset qua mach tu nap cua CH343 (giong esptool): RTS keo EN xuong, DTR giu IO9 cao."""
        self.ser.reset_input_buffer()
        self.rx = b""
        self.ser.dtr = False
        self.ser.rts = True
        time.sleep(0.15)
        self.ser.rts = False
        return self.wait_json(lambda d: d.get("evt") == "hello", timeout=10.0)


@pytest.fixture(scope="session")
def dock():
    ser = serial.Serial()
    ser.port, ser.baudrate, ser.timeout = PORT, BAUD, 0.1
    ser.dtr = False
    ser.rts = False
    try:
        ser.open()
    except serial.SerialException as e:
        pytest.skip(f"khong mo duoc {PORT}: {e}")
    d = Dock(ser)
    if NO_RESET:
        d.ser.reset_input_buffer()
    else:
        d.reset()  # bat dau tu trang thai sach, da thay "hello"
    yield d
    ser.close()
