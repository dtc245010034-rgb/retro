"""Gui mot file RV1 len dock qua USB: img_begin, cac img_chunk 1024 byte (dung-doi-tra-loi tung khoi, vi ghi flash
chan UART), img_end. Mat ket noi giua chung thi bao loi va goi img_abort neu con cong: anh cu van con nguyen."""
import base64
import logging
import string
import unicodedata
import zlib

from .link import CmdTimeout, DockError, LinkDown

log = logging.getLogger("retro.imgsend")

CHUNK = 1024
T_BEGIN, T_CHUNK, T_END, T_ABORT = 3.0, 3.0, 15.0, 2.0
MAX_NAME = 40
MAX_REOFFSET = 8   # so lan dock bao sai offset lien tiep ma khong tien them

LOST = "Mất kết nối dock, ảnh cũ vẫn còn"
ERRS = {
    "no fs": "Bộ nhớ ảnh của dock chưa sẵn sàng",
    "no space": "Dock hết chỗ chứa ảnh",
    "full": "Dock đã đủ 32 ảnh, hãy xóa bớt",
    "too big": "Ảnh quá lớn so với dock",
    "bad name": "Tên ảnh không hợp lệ",
    "crc": "Ảnh bị lỗi khi truyền, hãy thử lại",
    "format": "Dock không đọc được ảnh này",
    "size": "Ảnh bị lỗi khi truyền, hãy thử lại",
    "no upload": "Dock đã bỏ dở lần gửi, hãy thử lại",
    "offset": "Dock nhận sai thứ tự, hãy thử lại",
    "no file": "Ảnh không còn trên dock",
    "order": "Thứ tự không khớp với danh sách trên dock",
}


class SendError(Exception):
    """Loi gui anh, noi dung la cau tieng Viet cho nguoi dung."""


def dock_msg(err) -> str:
    return ERRS.get(err, "Dock không nhận được ảnh")


def clean_name(s) -> str:
    """Ten cho dock: NFC, chi chu cai Latin (co dau tieng Viet), chu so, khoang trang va - _ . ( ), toi da 40 ky tu."""
    s = unicodedata.normalize("NFC", str(s))
    out = []
    for c in s:
        if (unicodedata.category(c)[0] == "L" and "LATIN" in unicodedata.name(c, "")) or c in string.digits \
                or c.isspace() or c in "-_.()":
            out.append(" " if c.isspace() else c)
    t = " ".join("".join(out).split())
    return unicodedata.normalize("NFC", t[:MAX_NAME]).strip() or "Ảnh"


async def _abort(link):
    if getattr(link, "connected", False):
        try:
            await link.cmd("img_abort", T_ABORT)
        except Exception:
            pass


async def send(link, data: bytes, name: str, progress_cb=None) -> int:
    """Tra ve so file tren dock. Loi: SendError (thong bao tieng Viet)."""
    total = len(data)
    if total < 1:
        raise SendError("Ảnh rỗng")
    crc = zlib.crc32(data) & 0xFFFFFFFF
    best = -1

    def progress(pct):
        nonlocal best
        if progress_cb is not None and pct > best:
            best = pct
            progress_cb(pct)

    started = False
    try:
        try:
            await link.cmd("img_begin", T_BEGIN, name=clean_name(name), size=total, crc=crc)
        except DockError as e:
            raise SendError(dock_msg(e.err)) from None
        started = True
        progress(0)
        off, stuck, timeouts = 0, 0, 0
        while off < total:
            part = data[off:off + CHUNK]
            try:
                r = await link.cmd("img_chunk", T_CHUNK, off=off, data=base64.b64encode(part).decode("ascii"))
            except CmdTimeout:
                timeouts += 1
                if timeouts > 1:
                    raise
                continue  # mot lan thu lai: neu dock da nhan thi se bao offset kem have
            except DockError as e:
                if e.err == "bad value" and e.reply.get("key") == "data":
                    # vai byte rot tren UART lam hong base64: gui lai dung khoi nay
                    stuck += 1
                    if stuck > MAX_REOFFSET:
                        raise SendError(dock_msg("offset")) from None
                    continue
                if e.err != "offset":
                    raise SendError(dock_msg(e.err)) from None
                have = e.reply.get("have")
                timeouts = 0
                stuck += 1
                if not isinstance(have, int) or isinstance(have, bool) or not 0 <= have <= total or stuck > MAX_REOFFSET:
                    raise SendError(dock_msg("offset")) from None
                off = have
                continue
            timeouts = 0
            have = r.get("have")
            nxt = off + len(part)
            if have != nxt:
                stuck += 1
                if not isinstance(have, int) or isinstance(have, bool) or not 0 <= have <= total or stuck > MAX_REOFFSET:
                    raise SendError(dock_msg("offset"))
                off = have
                continue
            stuck = 0
            off = nxt
            progress(min(99, off * 100 // total))
        try:
            r = await link.cmd("img_end", T_END)
        except DockError as e:
            raise SendError(dock_msg(e.err)) from None
        k = r.get("file")
        if not isinstance(k, int) or isinstance(k, bool):
            raise SendError(dock_msg(None))
        progress(100)
        return k
    except (LinkDown, CmdTimeout):
        if started:
            await _abort(link)
        raise SendError(LOST) from None
    except BaseException:   # SendError, loi bat ngo hay huy tac vu: bo dang do ngay, dung de dock cho 30 s
        if started:
            await _abort(link)
        raise
