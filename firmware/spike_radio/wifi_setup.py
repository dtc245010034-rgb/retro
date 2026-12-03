#!/usr/bin/env python3
"""Nhap Wi-Fi cho spike_radio qua Serial. Chay trong terminal cua ban.

  python3 wifi_setup.py [--port /dev/ttyACM0]

Hoi SSID (mac dinh 402) va mat khau (getpass, khong hien tren man hinh), gui cho board, roi chi in
ket qua: connected / failed va trang thai khong co dia chi IP. Mat khau khong duoc luu, khong in,
khong ghi log. Board luu vao NVS cua no.

Mo cong co the lam board khoi dong lai (CH343), nen script doi board len tieng (hello hoac heap) roi moi gui.
Can pyserial.
"""
import argparse
import getpass
import json
import sys
import time

try:
    import serial
except ImportError:
    sys.exit("Can pyserial: pip install pyserial")


# Loi ma board tra cho chinh lenh {"cmd":"wifi"} (khong gom loi khoi tao radio).
WIFI_CMD_ERRORS = ("bad json", "line too long", "ssid/pass khong hop le")


class Reader:
    """Doc cac dong JSON tu cong, giu bo dem giua cac lan goi."""

    def __init__(self, ser):
        self.ser = ser
        self.buf = b""

    def lines(self, timeout):
        end = time.time() + timeout
        while time.time() < end:
            chunk = self.ser.read(256)
            if chunk:
                self.buf += chunk
            while b"\n" in self.buf:
                line, self.buf = self.buf.split(b"\n", 1)
                line = line.strip()
                if line.startswith(b"{"):
                    try:
                        yield json.loads(line)
                    except ValueError:
                        pass


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", default="/dev/ttyACM0")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--timeout", type=int, default=45, help="giay cho ket noi Wi-Fi")
    args = ap.parse_args()

    ssid = input("SSID [402]: ").strip() or "402"
    password = getpass.getpass("Mat khau (khong hien): ")

    ser = serial.Serial()
    ser.port = args.port
    ser.baudrate = args.baud
    ser.timeout = 0.2
    ser.dtr = False
    ser.rts = False
    try:
        ser.open()
    except serial.SerialException as e:
        sys.exit(f"Khong mo duoc {args.port}: {e}")

    rd = Reader(ser)
    # Doi board san sang: mo cong co the khoi dong lai board, nen ping den khi co JSON bat ky tra ve.
    print("Doi board...", flush=True)
    ready = False
    t_end = time.time() + 30
    last_ping = 0.0
    while time.time() < t_end and not ready:
        if time.time() - last_ping > 1.0:
            ser.write(b'{"cmd":"ping"}\n')
            last_ping = time.time()
        for msg in rd.lines(0.5):
            if msg.get("evt") in ("hello", "pong", "stage", "status") or "heap" in msg:
                ready = True
                break
    if not ready:
        sys.exit("Board khong tra loi (30 s). Kiem tra cong va thu rut cam lai.")
    # Dua board ve trang thai on dinh: doi den khi board in dong heap dau tien (da khoi dong xong).
    for msg in rd.lines(25):
        if "heap" in msg:
            break

    ser.reset_input_buffer()
    rd.buf = b""
    ser.write((json.dumps({"cmd": "wifi", "ssid": ssid, "pass": password}) + "\n").encode())
    password = None

    result = None
    for msg in rd.lines(args.timeout):
        if msg.get("evt") == "error":
            if msg.get("msg") in WIFI_CMD_ERRORS:
                sys.exit("Board tu choi lenh Wi-Fi: " + str(msg.get("msg")))
            # loi khac (vd khoi tao BLE/Zigbee) khong thuoc lenh wifi: in ra roi tiep tuc cho
            print("Board bao loi khac (bo qua, van cho ket qua Wi-Fi): " + str(msg.get("msg")), flush=True)
            continue
        if msg.get("evt") == "wifi" and msg.get("state") in ("connected", "failed"):
            result = msg
            break
    if result is None:
        print("failed: het gio, chua co ket qua (sai mat khau hoac mang khong o gan).")
        sys.exit(1)
    if result["state"] == "failed":
        print(f"failed (ma ly do {result.get('reason')}). Mat khau/SSID co the sai.")
        sys.exit(1)
    print(f"connected, rssi {result.get('rssi')} dBm")

    # Trang thai khong IP: doi dong bo gio va lan HTTPS dau.
    print("Doi dong bo gio va lan HTTPS dau (toi da 60 s)...", flush=True)
    t_end = time.time() + 60
    last = {}
    while time.time() < t_end:
        ser.write(b'{"cmd":"status"}\n')
        for msg in rd.lines(3):
            if msg.get("evt") == "status":
                last = msg
        if last.get("hok", 0) + last.get("hfail", 0) > 0:
            break
    print(
        "wifi={wifi} gio={time} https_ok={hok} https_fail={hfail}".format(
            wifi=last.get("wifi"),
            time="da dong bo" if last.get("time") else "chua",
            hok=last.get("hok"),
            hfail=last.get("hfail"),
        )
    )
    ser.close()


if __name__ == "__main__":
    main()
