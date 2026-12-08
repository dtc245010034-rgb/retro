"""Test dinh dang RV1 (Task 16): nen Python, giai nen lai, file mau cho test C++."""
import math
import os
import random
import struct

import pytest
from PIL import Image

from retro import rv

W, H = 160, 128
N = W * H
FB = N * 2
DATA = os.path.join(os.path.dirname(__file__), "..", "..", "tests", "host", "data", "rv")


def solid(v):
    return struct.pack("<H", v) * N


def noise(seed):
    r = random.Random(seed)
    return bytes(r.getrandbits(8) for _ in range(FB))


def gradient():
    # nen da dang: day mau doc, co doan lap va doan khac nhau
    return b"".join(struct.pack("<H", (x * 7 + y * 3) & 0xFFFF if x % 40 < 20 else 0x1234) for y in range(H) for x in range(W))


def moved(base):
    # doi vai diem tren khung `base` de co khung chi khac mot phan
    b = bytearray(base)
    for i in range(1000, 1010):
        b[i * 2: i * 2 + 2] = struct.pack("<H", 0xABCD)
    return bytes(b)


def test_roundtrip_still():
    x = [(gradient(), 0)]
    assert rv.decode(rv.encode(x)) == x


def test_roundtrip_anim_with_identical_frame():
    a = gradient()
    b = moved(a)
    x = [(a, 100), (a, 100), (b, 250)]
    assert rv.decode(rv.encode(x)) == x


def test_roundtrip_noise():
    x = [(noise(1), 0)]
    assert rv.decode(rv.encode(x)) == x
    y = [(noise(2), 40), (noise(3), 40)]
    assert rv.decode(rv.encode(y)) == y


def test_roundtrip_solid():
    x = [(solid(0xF81F), 0)]
    assert rv.decode(rv.encode(x)) == x
    z = [(solid(0), 0)]
    assert rv.decode(rv.encode(z)) == z


def test_identical_frame_is_tiny():
    a = gradient()
    one = rv.encode([(a, 100)])
    two = rv.encode([(a, 100), (a, 100)])
    # chi them: delay(2) + len(4) + toi da 2*ceil(20480/64) byte lenh
    assert len(two) - len(one) <= 6 + 2 * math.ceil(N / 64)


def test_encode_rejects():
    f = solid(1)
    with pytest.raises(ValueError):
        rv.encode([])
    with pytest.raises(ValueError):
        rv.encode([(f, 100)] * 121)
    with pytest.raises(ValueError):
        rv.encode([(f, 0), (f, 0)])
    for d in (1, 19, 10001, -5):
        with pytest.raises(ValueError):
            rv.encode([(f, d), (f, 100)])
    with pytest.raises(ValueError):
        rv.encode([(f[:-2], 100)])


def test_encode_max_frames_ok():
    x = [(solid(i), 20) for i in range(120)]
    assert rv.decode(rv.encode(x)) == x


def test_to_rgb565():
    def px(c):
        return rv.to_rgb565(Image.new("RGB", (W, H), c))[:2]
    assert px((255, 0, 0)) == b"\x00\xf8"
    assert px((0, 255, 0)) == b"\xe0\x07"
    assert px((0, 0, 255)) == b"\x1f\x00"
    assert len(rv.to_rgb565(Image.new("RGB", (W, H)))) == FB
    with pytest.raises(ValueError):
        rv.to_rgb565(Image.new("RGB", (10, 10)))


def test_to_rgb565_rounds_to_nearest():
    # 4 -> gan 0 (5 bit: 4*31/255=0.49), 5 -> 1 (0.6)
    assert rv.to_rgb565(Image.new("RGB", (W, H), (4, 0, 0)))[1] >> 3 == 0
    assert rv.to_rgb565(Image.new("RGB", (W, H), (5, 0, 0)))[1] >> 3 == 1


def test_write_samples():
    os.makedirs(DATA, exist_ok=True)
    a = gradient()
    samples = {
        "still": [(a, 0)],
        "anim3": [(a, 100), (a, 100), (moved(a), 250)],
        "noise": [(noise(7), 0)],
        "solid": [(solid(0xF81F), 0)],
    }
    for name, frames in samples.items():
        data = rv.encode(frames)
        with open(os.path.join(DATA, name + ".rv"), "wb") as f:
            f.write(data)
        with open(os.path.join(DATA, name + ".expect"), "wb") as f:
            f.write(b"".join(p for p, _ in frames))
        assert rv.decode(data) == frames
