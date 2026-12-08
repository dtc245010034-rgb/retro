import io
import os
import random
import time

import pytest
from PIL import Image

from retro import imgconv, rv


def png(w, h, color=(200, 30, 30), mode="RGB"):
    b = io.BytesIO()
    Image.new(mode, (w, h), color).save(b, "PNG")
    return b.getvalue()


def gif(frames, durations, **kw):
    b = io.BytesIO()
    frames[0].save(b, "GIF", save_all=True, append_images=frames[1:], duration=durations, loop=0, **kw)
    return b.getvalue()


def test_png_crop_gives_160x128():
    src = imgconv.load(png(300, 200))
    assert src.size == (300, 200) and src.frames == 1
    fr = rv.decode(imgconv.convert(src, (0, 0, 250, 200)))
    assert len(fr) == 1 and len(fr[0][0]) == 160 * 128 * 2 and fr[0][1] == 0


def test_crop_picks_region():
    im = Image.new("RGB", (300, 200), (0, 0, 255))
    im.paste((255, 0, 0), (0, 0, 150, 200))
    b = io.BytesIO(); im.save(b, "PNG")
    src = imgconv.load(b.getvalue())
    left = rv.decode(imgconv.convert(src, (0, 0, 100, 80)))[0][0]
    right = rv.decode(imgconv.convert(src, (200, 100, 100, 80)))[0][0]
    assert left[:2] == bytes([0x00, 0xF8]) and right[:2] == bytes([0x1F, 0x00])


def test_gif_three_frames_keep_delay():
    fs = [Image.new("RGB", (64, 48), c) for c in ((255, 0, 0), (0, 255, 0), (0, 0, 255))]
    src = imgconv.load(gif(fs, [100, 200, 300]))
    assert src.frames == 3
    out = rv.decode(imgconv.convert(src, (0, 0, 60, 48)))
    assert [d for _, d in out] == [100, 200, 300]


def test_gif_300_frames_reduced_total_time_kept():
    fs = [Image.new("RGB", (40, 32), (i % 256, 0, 0)) for i in range(300)]
    src = imgconv.load(gif(fs, 30))
    assert src.frames == 300
    out = rv.decode(imgconv.convert(src, (0, 0, 40, 32)))
    assert len(out) <= 120
    tot = sum(d for _, d in out)
    assert abs(tot - 300 * 30) <= 0.01 * 300 * 30


def test_transparent_gif_becomes_black():
    a = Image.new("RGBA", (32, 32), (0, 0, 0, 0))
    a.paste((255, 255, 255, 255), (16, 0, 32, 32))
    b = a.copy()
    src = imgconv.load(gif([a.convert("P"), b.convert("P")], 100, transparency=0, disposal=2))
    fr = rv.decode(imgconv.convert(src, (0, 0, 32, 32)))[0][0]
    assert fr[:2] == b"\x00\x00"                       # trai: trong suot -> den
    assert fr[2 * 159:2 * 159 + 2] == b"\xff\xff"       # phai: trang


def test_transparent_png_over_black():
    src = imgconv.load(png(40, 32, (255, 255, 255, 0), "RGBA"))
    fr = rv.decode(imgconv.convert(src, (0, 0, 40, 32)))[0][0]
    assert set(fr) == {0}


def test_huge_png_rejected():
    t = time.time()
    with pytest.raises(imgconv.ImgError, match="Ảnh quá lớn"):
        imgconv.load(png(8000, 8000, (1, 2, 3)))
    assert time.time() - t < 5


def test_noise_120_frames_fits_1mib():
    rnd = random.Random(1)
    fs = [Image.frombytes("RGB", (80, 64), rnd.randbytes(80 * 64 * 3)) for _ in range(120)]
    src = imgconv.load(gif(fs, 50))
    data = imgconv.convert(src, (0, 0, 80, 64))
    assert len(data) <= 1048576
    out = rv.decode(data)
    assert 1 <= len(out) < 120
    assert abs(sum(d for _, d in out) - 120 * 50) <= 120 * 50 * 0.02


def test_not_an_image():
    for junk in (b"", b"hello world", os.urandom(500), b"%PDF-1.4"):
        with pytest.raises(imgconv.ImgError, match="Không đọc được ảnh"):
            imgconv.load(junk)


def test_truncated_png():
    with pytest.raises(imgconv.ImgError):
        s = imgconv.load(png(300, 200)[:60])
        imgconv.convert(s, (0, 0, 300, 200))


def test_preview_png_is_160x128_and_rgb565():
    src = imgconv.load(png(300, 200, (255, 0, 0)))
    p = Image.open(io.BytesIO(imgconv.preview_png(src, (0, 0, 250, 200))))
    assert p.size == (160, 128) and p.getpixel((5, 5)) == (255, 0, 0)


def test_crop_is_clamped():
    src = imgconv.load(png(100, 80))
    assert imgconv.check_crop(src, (-5, -5, 9999, 9999)) == (0, 0, 100, 80)
    with pytest.raises(imgconv.ImgError):
        imgconv.check_crop(src, ("a", 0, 1, 1))


def test_gif_long_delays_groups_never_exceed_10s_and_total_kept():
    # 300 x 2 s = 600 s: gop theo thoi gian, moi nhom <= 10 s, tong giu +-1 %
    fs = [Image.new("RGB", (40, 32), (i % 256, 0, 0)) for i in range(300)]
    src = imgconv.load(gif(fs, 2000))
    out = rv.decode(imgconv.convert(src, (0, 0, 40, 32)))
    assert len(out) <= 120 and all(20 <= d <= 10000 for _, d in out)
    assert abs(sum(d for _, d in out) - 600000) <= 6000


def test_gif_300_x_5s_is_best_possible():
    # 300 x 5 s = 1,5 trieu ms nhung RV1 chi chua toi da 120 khung x 10 s = 1,2 trieu ms: khong the giu +-1 %.
    # Ket qua phai la toi uu: du 120 khung, moi khung 10 s, khong sai lech them.
    fs = [Image.new("RGB", (40, 32), (i % 256, 0, 0)) for i in range(300)]
    src = imgconv.load(gif(fs, 5000))
    out = rv.decode(imgconv.convert(src, (0, 0, 40, 32)))
    assert len(out) <= 120 and all(d <= 10000 for _, d in out)
    assert sum(d for _, d in out) == 1_200_000


def test_group_by_time_preserves_total_when_feasible():
    items = [(i, d) for i, d in enumerate([30, 5000, 40, 9000, 20, 20, 7000, 3000] * 40)]
    out = imgconv.group_by_time(items, 120)
    assert len(out) <= 120 and all(d <= 10000 for _, d in out)
    assert sum(d for _, d in out) == sum(d for _, d in items)


def test_corrupt_file_fails_at_load():
    data = bytearray(png(300, 200, (1, 2, 3)))
    data[len(data) // 2:len(data) // 2 + 20] = b"\x00" * 20     # hong giua IDAT, header van doc duoc
    with pytest.raises(imgconv.ImgError, match="Không đọc được ảnh"):
        imgconv.load(bytes(data[:-30]))


def test_total_pixel_cap(monkeypatch):
    assert imgconv.MAX_TOTAL_PIXELS <= 120_000_000
    monkeypatch.setattr(imgconv, "MAX_TOTAL_PIXELS", 100_000)
    fs = [Image.new("RGB", (100, 100), (i, 0, 0)) for i in range(11)]  # 110 000 diem
    with pytest.raises(imgconv.ImgError, match="Ảnh quá lớn"):
        imgconv.load(gif(fs, 100))


def test_halving_that_would_lose_duration_raises(monkeypatch):
    fs = [Image.new("RGB", (40, 32), (i * 2, 255 - i, i)) for i in range(120)]
    src = imgconv.load(gif(fs, 9000))
    monkeypatch.setattr(imgconv, "MAX_FILE", 2000)   # ep vong chia doi: 120 x 9000 ms > 60 x 10000 ms
    with pytest.raises(imgconv.ImgError, match="Hãy cắt ngắn GIF"):
        imgconv.convert(src, (0, 0, 40, 32))
