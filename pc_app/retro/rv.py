"""Dinh dang RV1: anh/GIF 160x128 RGB565 nen don gian de dock giai nen khong can heap.

Dac ta day du o docs/superpowers/plans/2026-12-09-chang5-anh-man-cho-plan.md.
Lenh duyet diem anh theo hang: 0x00..0x3F bo qua n+1 diem, 0x40..0x7F lap n+1 lan mot diem,
0x80..0xFF n+1 diem lien nhau. Khung dau coi khung truoc la den.
"""
import struct

W, H = 160, 128
NPIX = W * H
FRAME_BYTES = NPIX * 2
MAGIC = b"RV1\0"
MAX_FRAMES = 120
MIN_DELAY, MAX_DELAY = 20, 10000


def to_rgb565(img):
    """Anh RGB 160x128 -> 40960 byte RGB565 little-endian, lam tron gan nhat, khong dither."""
    if img.size != (W, H):
        raise ValueError("anh phai la %dx%d" % (W, H))
    if img.mode != "RGB":
        img = img.convert("RGB")
    raw = img.tobytes()
    out = bytearray(FRAME_BYTES)
    for i in range(NPIX):
        r, g, b = raw[3 * i], raw[3 * i + 1], raw[3 * i + 2]
        v = (((r * 31 + 127) // 255) << 11) | (((g * 63 + 127) // 255) << 5) | ((b * 31 + 127) // 255)
        out[2 * i] = v & 255
        out[2 * i + 1] = v >> 8
    return bytes(out)


def _encode_frame(cur, prev):
    """cur, prev: list diem u16 (prev: khung truoc hoac toan 0). Tra ve bytes lenh."""
    out = bytearray()
    i = 0
    while i < NPIX:
        if cur[i] == prev[i]:
            j = i
            while j < NPIX and j - i < 64 and cur[j] == prev[j]:
                j += 1
            out.append(j - i - 1)
            i = j
            continue
        v = cur[i]
        j = i + 1
        while j < NPIX and j - i < 64 and cur[j] == v:
            j += 1
        if j - i >= 2:
            out.append(0x40 | (j - i - 1))
            out += struct.pack("<H", v)
            i = j
            continue
        # literal: dung khi gap diem giong khung truoc hoac bat dau mot doan lap >= 3
        j = i + 1
        while j < NPIX and j - i < 128:
            if cur[j] == prev[j]:
                break
            if j + 2 < NPIX and cur[j] == cur[j + 1] == cur[j + 2]:
                break
            j += 1
        out.append(0x80 | (j - i - 1))
        out += struct.pack("<%dH" % (j - i), *cur[i:j])
        i = j
    return bytes(out)


def encode(frames):
    """frames: list (40960 byte RGB565, delay_ms). Tra ve bytes RV1."""
    n = len(frames)
    if n < 1 or n > MAX_FRAMES:
        raise ValueError("so khung phai tu 1 den %d" % MAX_FRAMES)
    for px, delay in frames:
        if len(px) != FRAME_BYTES:
            raise ValueError("moi khung phai dai %d byte" % FRAME_BYTES)
        if n == 1:
            if delay != 0 and not MIN_DELAY <= delay <= MAX_DELAY:
                raise ValueError("delay anh tinh phai la 0 hoac %d..%d" % (MIN_DELAY, MAX_DELAY))
        elif not MIN_DELAY <= delay <= MAX_DELAY:
            raise ValueError("delay phai trong %d..%d ms" % (MIN_DELAY, MAX_DELAY))
    out = bytearray(MAGIC + struct.pack("<HHHH", W, H, n, 0))
    prev = [0] * NPIX
    for px, delay in frames:
        cur = list(struct.unpack("<%dH" % NPIX, px))
        cmds = _encode_frame(cur, prev)
        out += struct.pack("<HI", delay, len(cmds)) + cmds
        prev = cur
    return bytes(out)


def decode(data):
    """Nguoc lai cua encode (dung cho test). Tra ve list (40960 byte, delay_ms); sai thi ValueError."""
    if len(data) < 12 or data[:4] != MAGIC:
        raise ValueError("sai magic")
    w, h, n, flags = struct.unpack_from("<HHHH", data, 4)
    if (w, h) != (W, H) or not 1 <= n <= MAX_FRAMES or flags != 0:
        raise ValueError("header sai")
    pos = 12
    prev = [0] * NPIX
    frames = []
    for _ in range(n):
        if pos + 6 > len(data):
            raise ValueError("cut cut")
        delay, ln = struct.unpack_from("<HI", data, pos)
        pos += 6
        if (n == 1 and delay != 0 and not MIN_DELAY <= delay <= MAX_DELAY) or (n > 1 and not MIN_DELAY <= delay <= MAX_DELAY):
            raise ValueError("delay sai")
        if pos + ln > len(data):
            raise ValueError("len vuot file")
        end = pos + ln
        cur = list(prev)
        p = 0
        while pos < end:
            c = data[pos]
            pos += 1
            k = (c & 0x3F) + 1 if c < 0x80 else (c & 0x7F) + 1
            if p + k > NPIX:
                raise ValueError("phu qua 20480 diem")
            if c < 0x40:
                pass
            elif c < 0x80:
                if pos + 2 > end:
                    raise ValueError("lenh cut")
                cur[p:p + k] = [struct.unpack_from("<H", data, pos)[0]] * k
                pos += 2
            else:
                if pos + 2 * k > end:
                    raise ValueError("lenh cut")
                cur[p:p + k] = struct.unpack_from("<%dH" % k, data, pos)
                pos += 2 * k
            p += k
        if p != NPIX or pos != end:
            raise ValueError("khung khong phu du")
        frames.append((struct.pack("<%dH" % NPIX, *cur), delay))
        prev = cur
    if pos != len(data):
        raise ValueError("thua byte cuoi file")
    return frames
