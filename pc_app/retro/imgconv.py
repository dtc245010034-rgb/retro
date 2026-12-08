"""Doi anh/GIF nguon thanh RV1 160x128 cho man cho cua dock.

Anh nguon giu nguyen byte goc trong RAM; moi lan cat/xem truoc/gui moi giai ma lai (tung khung mot) de khong
phinh bo nho. Chi nhan PNG, JPEG, GIF, WebP.
"""
import io
import struct
import warnings
from dataclasses import dataclass, field

from PIL import Image, ImageOps

from . import rv

Image.MAX_IMAGE_PIXELS = 40_000_000
MAX_PIXELS = Image.MAX_IMAGE_PIXELS
MAX_SRC_FRAMES = 1000            # GIF nhieu hon the la qua lon
MAX_TOTAL_PIXELS = 120_000_000   # tong diem anh moi khung cong lai, chan GIF "bom"
CACHE_PIXELS = 8_000_000         # khung dau nho hon muc nay duoc giu da giai ma de keo khung cat khong giai ma lai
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
    # Luu y: cache nay chi an toan vi moi viec xu ly anh chay tren MOT luong duy nhat (web.py, ThreadPoolExecutor(1));
    # PIL.Image khong an toan khi nhieu luong cung dung chung mot doi tuong.
    prep: object = field(default=None, repr=False, compare=False)  # khung dau da chuan hoa (neu nho)


def _open(data):
    try:
        with warnings.catch_warnings():
            warnings.simplefilter("ignore")  # Pillow canh bao anh lon; ta tu kiem kich thuoc ngay sau
            im = Image.open(io.BytesIO(data), formats=FORMATS)
    except Exception:
        raise ImgError("Không đọc được ảnh") from None
    return im


def _prep(im, still):
    """Khung PIL -> anh o he toa do cua nguoi dung: dung chieu EXIF (chi khi can), mode RGB/RGBA/L/LA."""
    if still:
        try:
            if im.getexif().get(274, 1) in (2, 3, 4, 5, 6, 7, 8):
                im = ImageOps.exif_transpose(im)
        except Exception:
            pass
    if im.mode not in ("RGB", "RGBA", "L", "LA"):
        im = im.convert("RGBA" if (im.mode == "P" and "transparency" in im.info) or "A" in im.mode else "RGB")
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
        im.load()  # giai ma khung dau ngay: file hong bao loi luc tha, khong doi toi luc xem truoc
        first = _prep(im, n == 1)
        size = first.size if n == 1 else (w, h)
        return Src(bytes(data), size, n, first if size[0] * size[1] <= CACHE_PIXELS else None)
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


def _render(im, crop):
    """Mot khung da chuan hoa (_prep) -> anh RGB 160x128 (cat, thu nho, ghep len nen den)."""
    x, y, w, h = crop
    out = im.resize((rv.W, rv.H), Image.LANCZOS, box=(x, y, x + w, y + h))
    if "A" in out.mode:
        out = out.convert("RGBA")
        bg = Image.new("RGBA", out.size, (0, 0, 0, 255))
        bg.alpha_composite(out)
        out = bg
    return out.convert("RGB")


def _delay(d):
    d = int(d or 0)
    if d <= 10:
        d = DEFAULT_DELAY   # GIF ghi 0 hoac 10 ms: trinh duyet cung doc la 100 ms
    return max(rv.MIN_DELAY, min(rv.MAX_DELAY, d))


def group_by_time(items, k):
    """Gop danh sach (anh, delay) thanh toi da k nhom theo THOI GIAN: moi nhom giu anh dau, delay cong lai va
    khong qua MAX_DELAY, nen tong thoi gian duoc giu nguyen. Khong the (tong > k * MAX_DELAY) thi chia deu theo
    so khung roi cat moi nhom o MAX_DELAY (tong ngan di, nhung giu ti le)."""
    total = sum(d for _, d in items)
    if len(items) <= k:
        return list(items)
    target = total / k
    while target <= rv.MAX_DELAY:
        out, cur, s = [], None, 0
        for it in items:
            if cur is not None and (s >= target or s + it[1] > rv.MAX_DELAY):
                out.append((cur, s))
                cur, s = None, 0
            if cur is None:
                cur = it[0]
            s += it[1]
        out.append((cur, s))
        if len(out) <= k:
            return out
        target *= 1.03
    n = len(items)
    out = []
    for i in range(k):
        a, b = i * n // k, (i + 1) * n // k
        out.append((items[a][0], min(rv.MAX_DELAY, sum(d for _, d in items[a:b]))))
    return out


def _frames(src: Src, crop):
    """Moi khung nguon -> (RGB 160x128, delay_ms), chua gop."""
    if src.frames == 1:
        im = src.prep if src.prep is not None else _prep(_open(src.data), True)
        return [(_render(im, crop), 0)]
    im = _open(src.data)
    out = []
    for i in range(src.frames):
        im.seek(i)
        out.append((_render(_prep(im, False), crop), _delay(im.info.get("duration"))))
    return out


def convert(src: Src, crop) -> bytes:
    crop = check_crop(src, crop)
    try:
        items = group_by_time(_frames(src, crop), rv.MAX_FRAMES)
        px = [(rv.to_rgb565(im), d) for im, d in items]
        while True:
            data = rv.encode([(p, 0 if len(px) == 1 else d) for p, d in px])
            if len(data) <= MAX_FILE:
                return data
            if len(px) == 1:
                raise ImgError("Ảnh quá phức tạp, không nén vừa 1 MB")
            newk = (len(px) + 1) // 2
            if sum(d for _, d in px) > newk * rv.MAX_DELAY:   # gop nua nua se phai cat bot thoi gian: bao loi, khong cat ngam
                raise ImgError("Ảnh động quá dài hoặc quá nhiều chi tiết để nén vừa 1 MB. Hãy cắt ngắn GIF.")
            px = group_by_time(px, newk)
    except ImgError:
        raise
    except Exception:
        raise ImgError("Không đọc được ảnh") from None


def preview_png(src: Src, crop) -> bytes:
    """Khung dau da qua RGB565 (dung nhu tren dock), PNG 160x128."""
    crop = check_crop(src, crop)
    try:
        im = src.prep
        if im is None:
            raw = _open(src.data)
            raw.seek(0)
            im = _prep(raw, src.frames == 1)
        px = rv.to_rgb565(_render(im, crop))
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
