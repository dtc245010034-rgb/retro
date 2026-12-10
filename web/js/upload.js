// Gui mot file RV1 len dock qua BLE (dung-doi-tra-loi tung khoi). Port tu pc_app/retro/imgsend.py.
import { DockError, BleDown, BleTimeout } from "./ble.js";

export const CHUNK = 1024, MAX_NAME = 40, MAX_REOFFSET = 8;
export const T_BEGIN = 5000, T_CHUNK = 5000, T_END = 15000, T_ABORT = 2000;
export const LOST = "Mất kết nối dock, ảnh cũ vẫn còn";
export const BUSY = "Dock đang nhận ảnh từ máy tính";
export const ERRS = {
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
  "busy": BUSY,
  "not allowed": "Dock không cho phép lệnh này qua Bluetooth",
};

export class SendError extends Error {
  constructor(msg) { super(msg); this.name = "SendError"; }
}

export const dockMsg = err => ERRS[err] || "Dock không nhận được ảnh";

export function cleanName(s) {
  const t = String(s).normalize("NFC").split("").filter(c => /[\p{Script=Latin}0-9\s\-_.()]/u.test(c) && (/\p{L}/u.test(c) ? /\p{Script=Latin}/u.test(c) : true))
    .map(c => (/\s/.test(c) ? " " : c)).join("").split(" ").filter(Boolean).join(" ");
  return t.slice(0, MAX_NAME).normalize("NFC").trim() || "Ảnh";
}

let _crcT = null;
export function crc32(u8) {
  if (!_crcT) {
    _crcT = new Uint32Array(256);
    for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; _crcT[n] = c >>> 0; }
  }
  let c = 0xFFFFFFFF;
  for (let i = 0; i < u8.length; i++) c = _crcT[(c ^ u8[i]) & 255] ^ (c >>> 8);
  return (c ^ 0xFFFFFFFF) >>> 0;
}

export function b64(u8) {
  let s = "";
  for (let i = 0; i < u8.length; i += 0x8000) s += String.fromCharCode.apply(null, u8.subarray(i, i + 0x8000));
  return btoa(s);
}

const isInt = v => Number.isInteger(v);

async function abort(dock) {
  if (!dock.connected) return;
  try { await dock.cmd("img_abort", {}, T_ABORT); } catch (_) { /* bo qua */ }
}

// Tra ve so file tren dock. Loi: SendError (cau tieng Viet).
export async function sendImage(dock, data, name, onProgress = () => {}) {
  const total = data.length;
  if (total < 1) throw new SendError("Ảnh rỗng");
  const crc = crc32(data);
  let best = -1;
  const progress = p => { if (p > best) { best = p; onProgress(p); } };
  let started = false;
  try {
    try { await dock.cmd("img_begin", { name: cleanName(name), size: total, crc }, T_BEGIN); }
    catch (e) { if (e instanceof DockError) throw new SendError(dockMsg(e.err)); throw e; }
    started = true;
    progress(0);
    let off = 0, stuck = 0, timeouts = 0;
    while (off < total) {
      const part = data.subarray(off, off + CHUNK);
      let r;
      try { r = await dock.cmd("img_chunk", { off, data: b64(part) }, T_CHUNK); }
      catch (e) {
        if (e instanceof BleTimeout) { if (++timeouts > 1) throw e; continue; }
        if (!(e instanceof DockError)) throw e;
        if (e.err === "bad value" && e.reply.key === "data") {
          if (++stuck > MAX_REOFFSET) throw new SendError(dockMsg("offset"));
          continue;
        }
        if (e.err !== "offset") throw new SendError(dockMsg(e.err));
        const have = e.reply.have;
        timeouts = 0;
        if (!isInt(have) || have < 0 || have > total || ++stuck > MAX_REOFFSET) throw new SendError(dockMsg("offset"));
        off = have;
        continue;
      }
      timeouts = 0;
      const nxt = off + part.length;
      if (r.have !== nxt) {
        if (!isInt(r.have) || r.have < 0 || r.have > total || ++stuck > MAX_REOFFSET) throw new SendError(dockMsg("offset"));
        off = r.have;
        continue;
      }
      stuck = 0;
      off = nxt;
      progress(Math.min(99, Math.floor(off * 100 / total)));
    }
    let r;
    try { r = await dock.cmd("img_end", {}, T_END); }
    catch (e) { if (e instanceof DockError) throw new SendError(dockMsg(e.err)); throw e; }
    if (!isInt(r.file)) throw new SendError(dockMsg(null));
    progress(100);
    return r.file;
  } catch (e) {
    if (started) await abort(dock);
    if (e instanceof BleDown || e instanceof BleTimeout) throw new SendError(LOST);
    throw e;
  }
}
