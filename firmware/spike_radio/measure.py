#!/usr/bin/env python3
"""Ghi log Serial cua spike_radio va cham nguong cua Task 1 (spike suc chua).

  python3 measure.py --minutes 30 [--port /dev/ttyACM0] [--log spike.log]

Nguong (task-1-brief):
  - min (heap thap nhat tu luc khoi dong) >= 40960
  - khong co khoi dong lai moi (dong 'rst:', 'hello' moi, hoac 'up' giam) sau khi bat dau do
  - HTTPS thanh cong >= 95%
  - sau thoi gian cho moi dong heap co zb == 1 va ble == 1 (2 = loi khoi tao), va khong co evt:error nao tu board
Ket qua:
  PASS          dat het, Wi-Fi da ket noi, du thoi gian, du so lan HTTPS
  FAIL          vi pham mot nguong, hoac board treo/mat cong
  INCONCLUSIVE  chua do duoc het: Wi-Fi chua tung ket noi (HTTPS khong do), hoac chay chua du thoi gian.
                Day KHONG phai PASS. Moi tieu chi van duoc in rieng (PASS/FAIL/NOT MEASURED).
Ma thoat: 0 PASS, 1 FAIL, 2 INCONCLUSIVE.
Log tho (kem moc thoi gian) ghi ra --log; khong chua mat khau (board khong bao gio in no). Can pyserial.
"""
import argparse
import json
import re
import statistics
import sys
import time

try:
    import serial
except ImportError:
    sys.exit("Can pyserial: pip install pyserial")

MIN_HEAP = 40960
HTTPS_RATE = 0.95
GRACE_S = 15          # mo cong co the lam board khoi dong lai; bo qua khoi dong lai trong luc nay
STALL_S = 12          # board in heap moi 5 s; im lang qua nguong nay = treo
PANIC_RE = re.compile(r"Guru Meditation|abort\(\)|Backtrace:|assert failed|Task watchdog|Rebooting\.\.\.|panic", re.I)
RST_RE = re.compile(r"\brst:0x[0-9a-f]+")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", default="/dev/ttyACM0")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--minutes", type=float, default=30.0, help="thoi gian do, tinh tu dong heap dau tien sau khi on dinh")
    ap.add_argument("--log", default=None, help="file log tho (mac dinh spike_<gio>.log)")
    ap.add_argument("--summary", default=None, help="file JSON tom tat (mac dinh <log>.json)")
    args = ap.parse_args()

    log_path = args.log or time.strftime("spike_%Y%m%d_%H%M%S.log")
    sum_path = args.summary or (log_path + ".json")

    ser = serial.Serial()
    ser.port = args.port
    ser.baudrate = args.baud
    ser.timeout = 0.5
    ser.dtr = False
    ser.rts = False
    try:
        ser.open()
    except serial.SerialException as e:
        sys.exit(f"Khong mo duoc {args.port}: {e}")

    log = open(log_path, "w", buffering=1)
    t_open = time.time()
    t0 = None                      # bat dau cua so do
    last_heap_t = None
    max_gap = 0.0
    stalls = 0
    resets = []                    # (giay tu t0, ly do)
    reset_at_open = 0
    panics = []
    other_lines = 0
    heaps = []                     # (min, heap, block)
    last = {}                      # heap line cuoi
    prev_up = None
    wifi_up_ever = False
    wifi_failed_seen = False
    wifi_states = {}
    time_ok_ever = False
    https_events = []              # dong evt https
    stage_lines = []
    errors = []
    zb_bad = []                    # (giay, gia tri zb) cua dong heap co zb != 1
    ble_bad = []
    serial_lost = None
    buf = b""
    interrupted = False

    def mark_reset(ts, reason):
        """Mot lan khoi dong lai sinh ra ca dong 'rst:' lan 'hello' nen gop cac su kien cach nhau < 20 s."""
        nonlocal reset_at_open
        if t0 is None:
            reset_at_open += 1
            return
        if resets and ts - t0 - resets[-1][0] < 20:
            return
        resets.append((round(ts - t0, 1), reason))

    print(f"Do tren {args.port}, {args.minutes} phut, log: {log_path}", flush=True)
    try:
        while True:
            now = time.time()
            if t0 is not None and now - t0 >= args.minutes * 60:
                break
            if t0 is not None and last_heap_t is not None and now - last_heap_t > STALL_S:
                gap = now - last_heap_t
                if gap > max_gap:
                    max_gap = gap
            try:
                chunk = ser.read(512)
            except (serial.SerialException, OSError) as e:
                serial_lost = str(e)
                break
            if not chunk:
                continue
            buf += chunk
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                line = raw.decode("utf-8", "replace").rstrip("\r")
                ts = time.time()
                log.write(f"{ts - t_open:9.1f} {line}\n")
                if RST_RE.search(line):
                    mark_reset(ts, "rst:")
                if PANIC_RE.search(line):
                    panics.append(line[:120])
                s = line.strip()
                if not s.startswith("{"):
                    if s:
                        other_lines += 1
                    continue
                try:
                    m = json.loads(s)
                except ValueError:
                    other_lines += 1
                    continue
                evt = m.get("evt")
                if evt == "hello":
                    # hello sau khi da bat dau do = khoi dong lai that su
                    mark_reset(ts, "hello reset=" + str(m.get("reset")))
                    prev_up = None
                elif evt == "stage":
                    stage_lines.append(m)
                elif evt == "wifi":
                    st = m.get("state")
                    wifi_states[st] = wifi_states.get(st, 0) + 1
                    if st == "connected":
                        wifi_up_ever = True
                    if st == "failed":
                        wifi_failed_seen = True
                elif evt == "time":
                    time_ok_ever = True
                elif evt == "https":
                    https_events.append(m)
                elif evt == "error":
                    errors.append(m.get("msg"))
                elif "heap" in m:
                    if t0 is None:
                        if ts - t_open < GRACE_S:
                            continue  # mo cong co the dang khoi dong lai board; doi het thoi gian cho
                        t0 = ts
                    last_heap_t = ts
                    up = m.get("up")
                    if prev_up is not None and up is not None and up + 2 < prev_up:
                        mark_reset(ts, f"up {prev_up}->{up}")
                    prev_up = up
                    last = m
                    if m.get("zb") != 1:
                        zb_bad.append((round(ts - t0, 1), m.get("zb")))
                    if m.get("ble") != 1:
                        ble_bad.append((round(ts - t0, 1), m.get("ble")))
                    heaps.append((m.get("min"), m.get("heap"), m.get("block")))
                    if m.get("wifi") == "up":
                        wifi_up_ever = True
                    if m.get("time"):
                        time_ok_ever = True
                    print(
                        f"\r[{(ts - t0) / 60:5.1f}/{args.minutes:.0f} min] heap={m.get('heap')} min={m.get('min')} "
                        f"block={m.get('block')} wifi={m.get('wifi')} https={m.get('hok')}/{m.get('hfail')} "
                        f"zb={m.get('zb')} ble={m.get('ble')} fps={m.get('fps')} resets={len(resets)}   ",
                        end="",
                        flush=True,
                    )
    except KeyboardInterrupt:
        interrupted = True
    print()
    ser.close()
    log.close()

    elapsed = (time.time() - t0) if t0 else 0.0
    done_full = (not interrupted) and serial_lost is None and t0 is not None and elapsed >= args.minutes * 60 - 1

    # ---- tieu chi
    mins = [h[0] for h in heaps if h[0] is not None]
    frees = [h[1] for h in heaps if h[1] is not None]
    blocks = [h[2] for h in heaps if h[2] is not None]
    crit = {}
    reasons_fail = []
    reasons_incon = []

    if not mins:
        crit["min_heap"] = ("NOT MEASURED", "khong nhan duoc dong heap nao")
        reasons_incon.append("khong co dong heap")
    else:
        lowest = min(mins)
        ok = lowest >= MIN_HEAP
        crit["min_heap"] = ("PASS" if ok else "FAIL", f"min thap nhat {lowest} (nguong {MIN_HEAP})")
        if not ok:
            reasons_fail.append("min < 40960")

    # heap thap nhat chi tinh luc dang tai nang (sau khi Zigbee/BLE da len), de so sanh
    nrst = len(resets)
    if t0 is None:
        crit["no_reset"] = ("NOT MEASURED", "chua bat dau")
    else:
        crit["no_reset"] = ("PASS" if nrst == 0 else "FAIL", f"{nrst} khoi dong lai moi sau khi bat dau do (bo qua {reset_at_open} luc mo cong)")
        if nrst:
            reasons_fail.append(f"{nrst} reset")
    if t0 is not None:
        if zb_bad or ble_bad:
            crit["radios"] = (
                "FAIL",
                f"sau thoi gian cho, zb != 1 o {len(zb_bad)} dong heap (dau tien {zb_bad[:1]}), "
                f"ble != 1 o {len(ble_bad)} dong (dau tien {ble_bad[:1]}); 2 = loi khoi tao",
            )
            reasons_fail.append("Zigbee/BLE khong chay (zb/ble != 1)")
        else:
            crit["radios"] = ("PASS", "moi dong heap deu zb=1 va ble=1")
    if errors:
        crit["init_errors"] = ("FAIL", f"{len(errors)} su kien evt:error tu board: {errors[:3]}")
        reasons_fail.append("board bao evt:error")
    if reset_at_open > 3:
        crit["boot_loop"] = ("FAIL", f"{reset_at_open} lan khoi dong lai truoc khi on dinh (boot loop?)")
        reasons_fail.append("boot loop")
    if panics:
        crit["panic"] = ("FAIL", f"{len(panics)} dong panic/abort: {panics[0]}")
        reasons_fail.append("panic")
    if max_gap > STALL_S:
        stalls = 1
        crit["stall"] = ("FAIL", f"board im lang toi da {max_gap:.0f} s")
        reasons_fail.append("board treo")
    if serial_lost:
        reasons_fail.append("mat cong Serial: " + serial_lost)

    attempts = int(last.get("hok", 0)) + int(last.get("hfail", 0)) if last else 0
    hok = int(last.get("hok", 0)) if last else 0
    expected = max(1, int(args.minutes * 2))
    if not wifi_up_ever:
        crit["https"] = (
            "NOT MEASURED",
            "Wi-Fi CHUA TUNG KET NOI (khong co mat khau hoac sai) nen HTTPS khong chay: hok="
            f"{hok} hfail={attempts - hok}" + (", board bao 'failed'" if wifi_failed_seen else ""),
        )
        reasons_incon.append("Wi-Fi chua tung ket noi, HTTPS chua do")
    elif attempts == 0:
        crit["https"] = ("NOT MEASURED", "Wi-Fi len nhung chua co lan HTTPS nao" + ("" if time_ok_ever else " (gio chua dong bo)"))
        reasons_incon.append("chua co lan HTTPS")
    else:
        rate = hok / attempts
        enough = attempts >= int(0.8 * expected)
        ok = rate >= HTTPS_RATE and (enough or not done_full)
        detail = f"{hok}/{attempts} thanh cong = {rate * 100:.1f}% (nguong 95%), du kien ~{expected} lan"
        if rate < HTTPS_RATE:
            crit["https"] = ("FAIL", detail)
            reasons_fail.append("HTTPS < 95%")
        elif done_full and not enough:
            crit["https"] = ("FAIL", detail + f"; qua it lan ({attempts} < {int(0.8 * expected)}), Wi-Fi co the roi suot")
            reasons_fail.append("qua it lan HTTPS")
        else:
            crit["https"] = ("PASS" if done_full else "PARTIAL", detail)

    if not done_full:
        why = "bi ngat" if interrupted else ("mat cong" if serial_lost else "chua den " + str(args.minutes) + " phut")
        reasons_incon.append(f"chay chua du thoi gian ({elapsed / 60:.1f}/{args.minutes} phut, {why})")

    if reasons_fail:
        verdict = "FAIL"
    elif reasons_incon:
        verdict = "INCONCLUSIVE"
    else:
        verdict = "PASS"

    steady = frees[len(frees) // 4:] if frees else []
    summary = {
        "verdict": verdict,
        "minutes_measured": round(elapsed / 60, 2),
        "minutes_requested": args.minutes,
        "heap_samples": len(heaps),
        "min_lowest": min(mins) if mins else None,
        "heap_free_min": min(frees) if frees else None,
        "heap_free_median": int(statistics.median(steady)) if steady else None,
        "heap_free_max": max(frees) if frees else None,
        "block_min": min(blocks) if blocks else None,
        "block_median": int(statistics.median(blocks)) if blocks else None,
        "resets_after_start": resets,
        "reset_at_open": reset_at_open,
        "panics": panics,
        "max_silence_s": round(max_gap, 1),
        "wifi_connected_ever": wifi_up_ever,
        "wifi_evt_counts": wifi_states,
        "time_synced_ever": time_ok_ever,
        "https_ok": hok,
        "https_attempts": attempts,
        "https_events_logged": len(https_events),
        "errors": errors,
        "zb_bad": zb_bad[:5],
        "ble_bad": ble_bad[:5],
        "non_json_lines": other_lines,
        "last_line": last,
        "stages": stage_lines,
        "criteria": {k: list(v) for k, v in crit.items()},
        "reasons_fail": reasons_fail,
        "reasons_inconclusive": reasons_incon,
        "log": log_path,
    }
    with open(sum_path, "w") as f:
        json.dump(summary, f, indent=1)

    print("=" * 60)
    for k, (st, detail) in crit.items():
        print(f"{k:12s} {st:13s} {detail}")
    print(f"heap trong   min {summary['heap_free_min']}  trung vi {summary['heap_free_median']}  max {summary['heap_free_max']}")
    print(f"khoi lien    min {summary['block_min']}  trung vi {summary['block_median']}")
    print(f"Wi-Fi da ket noi: {wifi_up_ever}   gio dong bo: {time_ok_ever}")
    for r in reasons_fail:
        print("FAIL:", r)
    for r in reasons_incon:
        print("INCONCLUSIVE:", r)
    print(f"VERDICT: {verdict}")
    print(f"Log: {log_path}   Tom tat: {sum_path}")
    sys.exit({"PASS": 0, "FAIL": 1, "INCONCLUSIVE": 2}[verdict])


if __name__ == "__main__":
    main()
