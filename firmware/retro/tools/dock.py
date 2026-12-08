#!/usr/bin/env python3
"""Gui lenh cho dock qua USB (firmware 0.4). Dung de thu bang tay tren board.

  python3 firmware/retro/tools/dock.py status
  python3 firmware/retro/tools/dock.py set brightness=40 theme=1 clock=1 idleSec=30 sound=false tempOffset=-1.5
  python3 firmware/retro/tools/dock.py notify "Thư điện tử" "Bạn Hoa" "Tối nay họp nhóm lúc 8 giờ"
  python3 firmware/retro/tools/dock.py beep 200
  python3 firmware/retro/tools/dock.py wifi add <ssid>      (hoi mat khau bang getpass; Enter rong = mang mo)
  python3 firmware/retro/tools/dock.py wifi list | scan | forget <ssid>
  python3 firmware/retro/tools/dock.py raw '{"id":1,"cmd":"hello"}'
Cong: --port (mac dinh $RETRO_PORT hoac /dev/ttyACM0; Windows: COM5). Mo cong KHONG reset board.
"""
import argparse
import getpass
import json
import os
import sys
import time

import serial


def parse_val(v):
    if v in ("true", "false"):
        return v == "true"
    try:
        return int(v)
    except ValueError:
        try:
            return float(v)
        except ValueError:
            return v


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", default=os.environ.get("RETRO_PORT", "/dev/ttyACM0"))
    ap.add_argument("--baud", type=int, default=int(os.environ.get("RETRO_BAUD", "921600")))
    ap.add_argument("cmd", choices=["status", "hello", "set", "notify", "beep", "wifi", "raw"])
    ap.add_argument("args", nargs="*")
    a = ap.parse_args()

    if a.cmd == "raw":
        line = " ".join(a.args)
    else:
        msg = {"id": 1, "cmd": a.cmd}
        if a.cmd == "set":
            for kv in a.args:
                k, _, v = kv.partition("=")
                msg[k] = parse_val(v)
        elif a.cmd == "notify":
            if len(a.args) != 3:
                sys.exit("notify can 3 doi so: app nguoi_gui noi_dung")
            msg.update(app=a.args[0], sender=a.args[1], body=a.args[2])
        elif a.cmd == "wifi":
            sub = a.args[0] if a.args else ""
            if sub == "add" and len(a.args) == 2:
                msg.update(cmd="wifi_add", ssid=a.args[1])
                msg["pass"] = getpass.getpass("Mat khau (Enter rong = mang mo): ")  # khong bao gio in ra
            elif sub == "forget" and len(a.args) == 2:
                msg.update(cmd="wifi_forget", ssid=a.args[1])
            elif sub in ("list", "scan") and len(a.args) == 1:
                msg["cmd"] = "wifi_" + sub
            else:
                sys.exit("dung: wifi add <ssid> | wifi list | wifi scan | wifi forget <ssid>")
        elif a.cmd == "beep" and a.args:
            msg["ms"] = int(a.args[0])
        line = json.dumps(msg, ensure_ascii=False)

    ser = serial.Serial()
    ser.port, ser.baudrate, ser.timeout = a.port, a.baud, 0.2
    ser.dtr = ser.rts = False  # khong keo EN/IO9: khong reset board
    ser.open()
    # Mo cong co the van lam CH343 reset dock: neu thay rac khoi dong thi doi "hello" roi moi gui.
    boot = ser.read(64)
    if boot:
        end = time.time() + 5
        while time.time() < end and b'"hello"' not in boot:
            boot = boot[-64:] + ser.read(max(1, ser.in_waiting))
    ser.reset_input_buffer()
    ser.write((line + "\n").encode())
    scan = a.cmd == "wifi" and a.args[:1] == ["scan"]
    end = time.time() + 3
    replied = False
    while time.time() < end:
        s = ser.readline().decode("utf-8", "replace").strip()
        if not s.startswith("{"):
            continue
        d = json.loads(s)
        if "evt" not in d:
            print(json.dumps(d, ensure_ascii=False, indent=2))
            if not scan or not d.get("ok"):
                return
            replied = True
            end = time.time() + 15  # ket qua quet toi qua su kien "scan"
        elif scan and replied and d.get("evt") == "scan":
            print(json.dumps(d, ensure_ascii=False, indent=2))
            return
    sys.exit("khong co tra loi" + (" (quet)" if replied else " trong 3 s"))


if __name__ == "__main__":
    main()
