// Doi anh/GIF thanh RV1 tren dien thoai. Port tu pc_app/retro/imgconv.py.
// Phan chi dung trinh duyet (ImageDecoder, createImageBitmap, OffscreenCanvas) chi chay khi duoc goi.
import { W, H, MAX_FRAMES, MAX_FILE, MIN_DELAY, MAX_DELAY, toRgb565, encode } from "./rv.js";

export const MAX_PIXELS = 40_000_000;
export const MAX_SRC_FRAMES = 1000;
export const MAX_TOTAL_PIXELS = 120_000_000;
export const DEFAULT_DELAY = 100;
export const ERR_UNREADABLE = "Không đọc được ảnh";
export const ERR_BIG = "Ảnh quá lớn";
export const ERR_CLOSED = "Ảnh đã được đóng, hãy chọn lại ảnh.";
export const ERR_NO_ANIM = "Trình duyệt này chưa mở được ảnh động. Hãy dùng Chrome trên Android hoặc chọn ảnh tĩnh.";
export const ERR_TOO_LONG = "Ảnh động quá dài hoặc quá nhiều chi tiết để nén vừa 1 MB. Hãy cắt ngắn GIF.";

export class ImgError extends Error {
  constructor(msg) { super(msg); this.name = "ImgError"; }
}

export function normDelay(d) {
  d = Math.trunc(d || 0);
  if (d <= 10) d = DEFAULT_DELAY; // GIF ghi 0 hoac 10 ms: trinh duyet cung doc la 100 ms
  return Math.max(MIN_DELAY, Math.min(MAX_DELAY, d));
}

// items: [{img, delay}] -> toi da k nhom, cung thuat toan group_by_time cua Python.
export function groupByTime(items, k) {
  let total = 0;
  for (const it of items) total += it.delay;
  if (items.length <= k) return items.slice();
  let target = total / k;
  while (target <= MAX_DELAY) {
    const out = [];
    let cur = null, s = 0, has = false;
    for (const it of items) {
      if (has && (s >= target || s + it.delay > MAX_DELAY)) {
        out.push({ img: cur, delay: s });
        cur = null; has = false; s = 0;
      }
      if (!has) { cur = it.img; has = true; }
      s += it.delay;
    }
    out.push({ img: cur, delay: s });
    if (out.length <= k) return out;
    target *= 1.03;
  }
  const n = items.length;
  const out = [];
  for (let i = 0; i < k; i++) {
    const a = Math.floor(i * n / k), b = Math.floor((i + 1) * n / k);
    let sum = 0;
    for (let t = a; t < b; t++) sum += items[t].delay;
    out.push({ img: items[a].img, delay: Math.min(MAX_DELAY, sum) });
  }
  return out;
}

// Loi cua convert: nhan cac khung da ve ra 160x128, {rgba | px(RGB565), delay}. Anh 1 khung: delay 0.
export function convertRendered(frames, maxFile = MAX_FILE) {
  let items = groupByTime(frames.map(f => ({ img: f.px || toRgb565(f.rgba), delay: f.delay })), MAX_FRAMES);
  for (;;) {
    const data = encode(items.map(it => ({ px: it.img, delay: items.length === 1 ? 0 : it.delay })));
    if (data.length <= maxFile) return data;
    if (items.length === 1) throw new ImgError("Ảnh quá phức tạp, không nén vừa 1 MB");
    const newk = Math.floor((items.length + 1) / 2);
    let sum = 0;
    for (const it of items) sum += it.delay;
    if (sum > newk * MAX_DELAY) throw new ImgError(ERR_TOO_LONG);
    items = groupByTime(items, newk);
  }
}

export function checkCrop(src, crop) {
  const v = Array.from(crop || [], x => Math.round(Number(x)));
  if (v.length !== 4 || v.some(x => !Number.isFinite(x))) throw new ImgError("Khung cắt không hợp lệ");
  let [x, y, w, h] = v;
  x = Math.max(0, Math.min(x, src.w - 1));
  y = Math.max(0, Math.min(y, src.h - 1));
  w = Math.max(1, Math.min(w, src.w - x));
  h = Math.max(1, Math.min(h, src.h - y));
  return [x, y, w, h];
}

export function checkLimits(w, h, n) {
  if (!(w >= 1 && h >= 1)) throw new ImgError(ERR_UNREADABLE);
  if (w * h > MAX_PIXELS) throw new ImgError(ERR_BIG);
  if (n > MAX_SRC_FRAMES || w * h * n > MAX_TOTAL_PIXELS) throw new ImgError(ERR_BIG);
}

// Nhan dang dinh dang bang byte dau (chi PNG/JPEG/GIF/WebP) va doc kich thuoc tu header, khong giai ma.
// Tra ve {type, w, h, animated} (animated: true/false/null = chua biet) hoac null.
export function imageInfo(u8) {
  const n = u8.length;
  const be16 = o => (u8[o] << 8) | u8[o + 1];
  const le16 = o => u8[o] | (u8[o + 1] << 8);
  const le24 = o => u8[o] | (u8[o + 1] << 8) | (u8[o + 2] << 16);
  const ascii = (o, s) => { for (let i = 0; i < s.length; i++) if (u8[o + i] !== s.charCodeAt(i)) return false; return true; };
  if (n >= 24 && u8[0] === 0x89 && ascii(1, "PNG") && u8[4] === 13 && u8[5] === 10 && u8[6] === 26 && u8[7] === 10) {
    const w = ((u8[16] << 24) | (u8[17] << 16) | (u8[18] << 8) | u8[19]) >>> 0;
    const h = ((u8[20] << 24) | (u8[21] << 16) | (u8[22] << 8) | u8[23]) >>> 0;
    return { type: "image/png", w, h, animated: false };
  }
  if (n >= 10 && (ascii(0, "GIF87a") || ascii(0, "GIF89a"))) {
    return { type: "image/gif", w: le16(6), h: le16(8), animated: null };
  }
  if (n >= 4 && u8[0] === 0xff && u8[1] === 0xd8) {
    let p = 2;
    while (p + 4 <= n) {
      if (u8[p] !== 0xff) { p++; continue; }
      const m = u8[p + 1];
      if (m === 0xff) { p++; continue; }
      if (m === 0x01 || (m >= 0xd0 && m <= 0xd9)) { p += 2; continue; }
      if (m >= 0xc0 && m <= 0xcf && m !== 0xc4 && m !== 0xc8 && m !== 0xcc) {
        if (p + 9 > n) return null;
        return { type: "image/jpeg", w: be16(p + 7), h: be16(p + 5), animated: false };
      }
      p += 2 + be16(p + 2);
    }
    return null;
  }
  if (n >= 30 && ascii(0, "RIFF") && ascii(8, "WEBP")) {
    if (ascii(12, "VP8 ")) return { type: "image/webp", w: le16(26) & 0x3fff, h: le16(28) & 0x3fff, animated: false };
    if (ascii(12, "VP8L") && u8[20] === 0x2f) {
      const w = 1 + (u8[21] | ((u8[22] & 0x3f) << 8));
      const h = 1 + ((u8[22] >> 6) | (u8[23] << 2) | ((u8[24] & 0x0f) << 10));
      return { type: "image/webp", w, h, animated: false };
    }
    if (ascii(12, "VP8X")) return { type: "image/webp", w: 1 + le24(24), h: 1 + le24(27), animated: (u8[20] & 2) !== 0 };
  }
  return null;
}

// File -> src {w, h, n, type, buf, first, dec}. Bo nho gioi han: chi giu byte file goc va MOT khung dau;
// cac khung khac duoc giai ma tung khung luc ve (xem withFrame). Chi dung trong trinh duyet.
export async function load(file) {
  let dec = null, src = null;
  try {
    const buf = await file.arrayBuffer();
    const info = imageInfo(new Uint8Array(buf, 0, Math.min(buf.byteLength, 65536 * 4)));
    if (!info) throw new ImgError(ERR_UNREADABLE);
    checkLimits(info.w, info.h, 1);   // kiem tra truoc khi giai ma de anh "bom" khong lam sap tab
    src = { w: info.w, h: info.h, n: 1, type: info.type, buf, first: null, dec: null };
    const maybeAnim = info.type === "image/gif" || (info.type === "image/webp" && info.animated);
    if (maybeAnim) {
      if (typeof ImageDecoder === "undefined") throw new ImgError(ERR_NO_ANIM);
      dec = new ImageDecoder({ data: buf, type: info.type });
      await dec.completed;                       // frameCount chi day du sau khi doc het du lieu
      await dec.tracks.ready;
      const n = Math.max(1, dec.tracks.selectedTrack.frameCount);
      checkLimits(info.w, info.h, n);
      if (n > 1) {
        src.n = n;
        src.dec = dec;
        dec = null;
        await withFrame(src, 0, async img => { src.first = await createImageBitmap(img); });
        return src;
      }
      dec.close();
      dec = null;
    }
    const bitmap = await createImageBitmap(new Blob([buf], { type: info.type }), { imageOrientation: "from-image" });
    src.first = bitmap;
    src.w = bitmap.width;
    src.h = bitmap.height;
    return src;
  } catch (e) {
    if (dec) try { dec.close(); } catch (_) { /* da dong */ }
    if (src) close(src);
    if (e instanceof ImgError) throw e;
    throw new ImgError(ERR_UNREADABLE);
  }
}

// Giai phong tai nguyen cua src.
export function close(src) {
  if (src.first && src.first.close) src.first.close();
  if (src.dec) src.dec.close();
  src.first = null; src.dec = null;
}

// Giai ma khung i, goi fn(image, durationMs), dong khung ngay sau do.
async function withFrame(src, i, fn) {
  if (!src.dec) throw new ImgError(ERR_CLOSED);
  const r = await src.dec.decode({ frameIndex: i });
  try {
    return await fn(r.image, Math.round((r.image.duration || 0) / 1000));
  } finally {
    r.image.close();
  }
}

function draw(source, crop) {
  const [x, y, w, h] = crop;
  const cv = new OffscreenCanvas(W, H);
  const ctx = cv.getContext("2d", { willReadFrequently: true });
  ctx.fillStyle = "#000";
  ctx.fillRect(0, 0, W, H);
  ctx.imageSmoothingEnabled = true;
  ctx.imageSmoothingQuality = "high";
  ctx.drawImage(source, x, y, w, h, 0, 0, W, H);
  return ctx.getImageData(0, 0, W, H).data;
}

// Cat + thu ve 160x128 tren nen den (alpha ghep len den). Khung 0 dung ban da giu; khung khac giai ma roi bo.
export async function render(src, crop, frameIdx = 0) {
  const c = checkCrop(src, crop);
  if (frameIdx === 0 && src.first) return draw(src.first, c);
  if (!src.dec) throw new ImgError(ERR_CLOSED);
  return withFrame(src, frameIdx, img => draw(img, c));
}

export async function convert(src, crop) {
  const c = checkCrop(src, crop);
  try {
    const frames = [];
    if (src.n > 1 && !src.dec) throw new ImgError(ERR_CLOSED);
    if (src.n === 1) {
      if (!src.first) throw new ImgError(ERR_CLOSED);
      frames.push({ px: toRgb565(draw(src.first, c)), delay: 0 });
    } else {
      for (let i = 0; i < src.n; i++) {
        frames.push(await withFrame(src, i, (img, ms) => ({ px: toRgb565(draw(img, c)), delay: normDelay(ms) })));
      }
    }
    return convertRendered(frames);
  } catch (e) {
    if (e instanceof ImgError) throw e;
    throw new ImgError(ERR_UNREADABLE);
  }
}
