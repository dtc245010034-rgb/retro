"""Sinh fixtures cho web/tests tu pc_app/retro/rv.py va imgconv.py (nguon su that)."""
import json
import os
import random
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "pc_app"))
from retro import rv, imgconv  # noqa: E402

OUT = os.path.join(HERE, "fixtures")
os.makedirs(OUT, exist_ok=True)
rnd = random.Random(1234)
N = rv.NPIX


def pack(px):
    return struct.pack("<%dH" % N, *px)


def noisy():
    return [rnd.randrange(65536) for _ in range(N)]


def blocky(base):
    # vung lap, vung doan ngan, vung giong khung truoc
    px = list(base)
    for _ in range(80):
        a = rnd.randrange(N)
        ln = rnd.choice([1, 2, 3, 5, 64, 65, 130, 300])
        v = rnd.randrange(65536)
        for i in range(a, min(N, a + ln)):
            px[i] = v
    return px


sets = {}
sets["single"] = [(noisy(), 0)]
sets["single_flat"] = [([0x07E0] * N, 0)]
f0 = blocky([0] * N)
frames = [f0]
for _ in range(4):
    frames.append(blocky(frames[-1]))
sets["five"] = [(p, 100 + 50 * i) for i, p in enumerate(frames)]
sets["five_same"] = [(f0, 20), (f0, 10000), (f0, 500), (blocky(f0), 33), (blocky(f0), 99)]
# triple-run ngay sau literal, va 3 diem cuoi giong nhau (kiem bien j+2 < NPIX)
distinct = [(i * 7 + 1) % 65536 for i in range(N)]
mid = list(distinct)
mid[500:503] = [777] * 3
tail = list(distinct)
tail[N - 3:] = [888] * 3
sets["mid_triple"] = [(mid, 0)]
sets["tail_triple"] = [(tail, 0)]
for name, fr in sets.items():
    data = rv.encode([(pack(p), d) for p, d in fr])
    meta = {"delays": [d for _, d in fr]}
    with open(os.path.join(OUT, name + ".bin"), "wb") as f:
        for p, _ in fr:
            f.write(pack(p))
    with open(os.path.join(OUT, name + ".json"), "w") as f:
        json.dump(meta, f)
    with open(os.path.join(OUT, name + ".rv"), "wb") as f:
        f.write(data)

cases = []
def add(delays, k):
    items = [(i, d) for i, d in enumerate(delays)]
    out = imgconv.group_by_time(items, k)
    cases.append({"delays": delays, "k": k, "out": [[a, d] for a, d in out]})

add([100, 100, 100], 120)
add([30, 5000, 40, 9000, 20, 20, 7000, 3000] * 40, 120)
add([2000] * 300, 120)
add([5000] * 300, 120)
add([100] * 500, 120)
add([20] * 7, 3)
add([9000, 9000, 9000, 20], 2)
add([rnd.choice([20, 40, 100, 1000, 6000, 10000]) for _ in range(400)], 120)
add([rnd.choice([20, 100, 9999]) for _ in range(61)], 30)
with open(os.path.join(OUT, "group_cases.json"), "w") as f:
    json.dump(cases, f)


# Ca group_by_time ngau nhien + bien (cung nguon: imgconv.group_by_time)
for delays, k in [([100] * 6, 3), ([10000] * 6, 3), ([50, 50, 100, 100], 2), ([20] * 121, 120), ([100] * 240, 120)]:
    add(delays, k)
for _ in range(300):
    n = rnd.randrange(2, 200)
    k = rnd.randrange(1, n)
    add([rnd.choice([20, 30, 100, 250, 1000, 4000, 9000, 10000]) for _ in range(n)], k)
with open(os.path.join(OUT, "group_cases.json"), "w") as f:
    json.dump(cases, f)

# Ca convert: nhieu khung ngau nhien (xorshift32, cung bo sinh voi JS), ket qua Python luu dang sha256+do dai
import hashlib
from unittest import mock
from PIL import Image


def xs(seed):
    x = seed
    while True:
        x ^= (x << 13) & 0xFFFFFFFF
        x ^= x >> 17
        x ^= (x << 5) & 0xFFFFFFFF
        yield x


def expand(v):
    r, g, b = v >> 11, (v >> 5) & 63, v & 31
    return ((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2))


def noise_img(gen):
    im = Image.new("RGB", (rv.W, rv.H))
    px = []
    for _ in range(N):
        v = next(gen) & 0xFFFF
        px.append(expand(v))
    im.putdata(px)
    return im


conv_cases = []
def add_conv(name, nframes, delays, flat=False):
    gen = xs(2463534242)
    imgs = [Image.new("RGB", (rv.W, rv.H), (i * 9 % 256, 3, 4)) if flat else noise_img(gen) for i in range(nframes)]
    src = imgconv.Src(b"", (rv.W, rv.H), nframes)
    entry = {"name": name, "n": nframes, "delays": delays, "flat": flat}
    with mock.patch.object(imgconv, "_frames", lambda s, c: list(zip(imgs, delays))):
        try:
            data = imgconv.convert(src, (0, 0, rv.W, rv.H))
            entry["sha256"] = hashlib.sha256(data).hexdigest()
            entry["len"] = len(data)
        except imgconv.ImgError as e:
            entry["error"] = str(e)
    conv_cases.append(entry)

add_conv("boundary_ok", 41, [5000] * 40 + [10000])           # tong == newk * 10000: khong loi
add_conv("boundary_err", 41, [5000] * 39 + [5001, 10000])    # tong = newk * 10000 + 1: loi
add_conv("odd_halving", 41, [100] * 41)
add_conv("max_frames", 121, [100] * 121, flat=True)
add_conv("single_noise", 1, [0])
with open(os.path.join(OUT, "convert_cases.json"), "w") as f:
    json.dump(conv_cases, f)
print("ok")
