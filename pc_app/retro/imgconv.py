"""Doi anh/GIF nguon thanh RV1 160x128 cho man cho cua dock.

Anh nguon giu nguyen byte goc trong RAM; moi lan cat/xem truoc/gui moi giai ma lai (tung khung mot) de khong
phinh bo nho. Chi nhan PNG, JPEG, GIF, WebP.
"""
import io
import struct
import warnings
from dataclasses import dataclass

from PIL import Image, ImageOps

from . import rv

Image.MAX_IMAGE_PIXELS = 40_000_000
MAX_PIXELS = Image.MAX_IMAGE_PIXELS
MAX_SRC_FRAMES = 2000            # GIF nhieu hon the la qua lon
MAX_TOTAL_PIXELS = 600_000_000   # tong diem anh moi khung cong lai, chan GIF "bom"
MAX_FILE = 1048576               # gioi han moi file tren dock
FORMATS = ["PNG", "JPEG", "GIF", "WEBP"]
DEFAULT_DELAY = 100


class ImgError(Exception):
    """Thong bao tieng Viet cho nguoi dung."""


@dataclass
class Src:
    data: bytes
    size: tuple
    frames: int


def _open(data):
    try:
        with warnings.catch_warnings():
            warnings.simplefilter("ignore")  # Pillow canh bao anh lon; ta tu kiem kich thuoc ngay sau
            im = Image.open(io.BytesIO(data), formats=FORMATS)
    except Exception:
        raise ImgError("Không đọc được ảnh") from None
    return im


def load(data: bytes) -> Src:
    try:
        im = _open(data)
        w, h = im.size
        if w < 1 or h < 1:
            raise ImgError("Không đọc được ảnh")
        if w * h > MAX_PIXELS:
            raise ImgError("Ảnh quá lớn")
        n = max(1, getattr(im, "n_frames", 1))
        if n > MAX_SRC_FRAMES or w * h * n > MAX_TOTAL_PIXELS:
            raise ImgError("Ảnh quá lớn")
        if n == 1:
            try:
                if im.getexif().get(274, 1) in (5, 6, 7, 8):
                    w, h = h, w
            except Exception:
                pass
        return Src(bytes(data), (w, h), n)
    except ImgError:
        raise
    except Exception:  # DecompressionBombError, file cut, SyntaxError cua plugin...
        raise ImgError("Không đọc được ảnh") from None


def check_crop(src: Src, crop):
    try:
        x, y, w, h = (int(round(float(v))) for v in crop)
    except (TypeError, ValueError):
        raise ImgError("Khung cắt không hợp lệ") from None
    sw, sh = src.size
    x, y = max(0, min(x, sw - 1)), max(0, min(y, sh - 1))
    w, h = max(1, min(w, sw - x)), max(1, min(h, sh - y))
    return x, y, w, h


def _render(im, crop, still):
    """Mot khung PIL -> anh RGB 160x128 (cat, thu nho, ghep len nen den)."""
    if still:
        im = ImageOps.exif_transpose(im)
    x, y, w, h = crop
    if im.mode not in ("RGB", "RGBA", "L", "LA"):
        im = im.convert("RGBA" if (im.mode == "P" and "transparency" in im.info) or "A" in im.mode else "RGB")
    out = im.resize((rv.W, rv.H), Image.LANCZOS, box=(x, y, x + w, y + h))
    if "A" in out.mode:
        out = out.convert("RGBA")
        bg = Image.new("RGBA", out.size, (0, 0, 0, 255))
        bg.alpha_composite(out)
        out = bg
    return out.convert("RGB")


def _group(items, k):
    """Gop n phan tu (anh, delay) thanh k nhom deu: giu anh dau nhom, cong delay."""
    n = len(items)
    out = []
    for i in range(k):
        a, b = i * n // k, (i + 1) * n // k
        out.append((items[a][0], sum(d for _, d in items[a:b])))
    return out


def _delay(d):
    d = int(d or 0)
    if d <= 10:
        d = DEFAULT_DELAY   # GIF ghi 0 hoac 10 ms: trinh duyet cung doc la 100 ms
    return d


def _frames(src: Src, crop):
    """Danh sach (RGB 160x128, delay_ms thuc cong don) cho cac khung duoc giu (toi da 120)."""
    im = _open(src.data)
    n = src.frames
    keep = n if n <= rv.MAX_FRAMES else rv.MAX_FRAMES
    pick = {i * n // keep for i in range(keep)}
    delays = []
    imgs = {}
    for i in range(n):
        im.seek(i)
        delays.append(_delay(im.info.get("duration")) if n > 1 else 0)
        if i in pick:
            imgs[i] = _render(im, crop, n == 1)
    if n == 1:
        return [(imgs[0], 0)]
    out = []
    for i in range(keep):
        a, b = i * n // keep, (i + 1) * n // keep
        out.append((imgs[a], sum(delays[a:b])))
    return out


def _clamp(d):
    return max(rv.MIN_DELAY, min(rv.MAX_DELAY, d))


def convert(src: Src, crop) -> bytes:
    crop = check_crop(src, crop)
    try:
        fr = _frames(src, crop)
        px = [(rv.to_rgb565(im), d) for im, d in fr]
        while True:
            data = rv.encode([(p, 0 if len(px) == 1 else _clamp(d)) for p, d in px])
            if len(data) <= MAX_FILE:
                return data
            if len(px) == 1:
                raise ImgError("Ảnh quá phức tạp, không nén vừa 1 MB")
            px = _group(px, (len(px) + 1) // 2)
    except ImgError:
        raise
    except Exception:
        raise ImgError("Không đọc được ảnh") from None


def preview_png(src: Src, crop) -> bytes:
    """Khung dau da qua RGB565 (dung nhu tren dock), PNG 160x128."""
    crop = check_crop(src, crop)
    try:
        im = _open(src.data)
        im.seek(0)
        px = rv.to_rgb565(_render(im, crop, src.frames == 1))
    except ImgError:
        raise
    except Exception:
        raise ImgError("Không đọc được ảnh") from None
    vals = struct.unpack("<%dH" % rv.NPIX, px)
    raw = bytearray(rv.NPIX * 3)
    for i, v in enumerate(vals):
        r, g, b = v >> 11, (v >> 5) & 63, v & 31
        raw[3 * i], raw[3 * i + 1], raw[3 * i + 2] = (r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)
    out = io.BytesIO()
    Image.frombytes("RGB", (rv.W, rv.H), bytes(raw)).save(out, "PNG")
    return out.getvalue()
