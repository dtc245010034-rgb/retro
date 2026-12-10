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
print("ok")
