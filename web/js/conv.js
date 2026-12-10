// Doi anh/GIF thanh RV1 tren dien thoai. Port tu pc_app/retro/imgconv.py.
// Phan chi dung trinh duyet (ImageDecoder, createImageBitmap, OffscreenCanvas) chi chay khi duoc goi.
import { W, H, MAX_FRAMES, MAX_FILE, MIN_DELAY, MAX_DELAY, toRgb565, encode } from "./rv.js";

export const MAX_PIXELS = 40_000_000;
export const MAX_SRC_FRAMES = 1000;
export const MAX_TOTAL_PIXELS = 120_000_000;
export const DEFAULT_DELAY = 100;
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

// Loi cua convert: nhan cac khung da ve ra 160x128 RGBA, {rgba, delay}. Anh 1 khung: delay 0.
export function convertRendered(frames) {
  let items = groupByTime(frames.map(f => ({ img: toRgb565(f.rgba), delay: f.delay })), MAX_FRAMES);
  for (;;) {
    const data = encode(items.map(it => ({ px: it.img, delay: items.length === 1 ? 0 : it.delay })));
    if (data.length <= MAX_FILE) return data;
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

function checkLimits(w, h, n) {
  if (w < 1 || h < 1) throw new ImgError("Không đọc được ảnh");
  if (w * h > MAX_PIXELS) throw new ImgError("Ảnh quá lớn");
  if (n > MAX_SRC_FRAMES || w * h * n > MAX_TOTAL_PIXELS) throw new ImgError("Ảnh quá lớn");
}

// File -> {w, h, frames: [{bitmap, delay}]}. Anh tinh: delay 0. Chi dung trong trinh duyet.
export async function load(file) {
  try {
    const type = file.type || "";
    const animated = (type === "image/gif" || type === "image/webp") && typeof ImageDecoder !== "undefined";
    if (animated) {
      const dec = new ImageDecoder({ data: file.stream(), type });
      await dec.tracks.ready;
      const track = dec.tracks.selectedTrack;
      const n = Math.max(1, track.frameCount);
      if (n > 1) {
        const first = await dec.decode({ frameIndex: 0 });
        const w = first.image.displayWidth, h = first.image.displayHeight;
        first.image.close();
        checkLimits(w, h, n);
        const frames = [];
        for (let i = 0; i < n; i++) {
          const r = await dec.decode({ frameIndex: i });
          const bitmap = await createImageBitmap(r.image);
          const delay = normDelay(Math.round((r.image.duration || 0) / 1000));
          r.image.close();
          frames.push({ bitmap, delay });
        }
        dec.close();
        return { w, h, frames };
      }
      dec.close();
    }
    const bitmap = await createImageBitmap(file, { imageOrientation: "from-image" });
    checkLimits(bitmap.width, bitmap.height, 1);
    return { w: bitmap.width, h: bitmap.height, frames: [{ bitmap, delay: 0 }] };
  } catch (e) {
    if (e instanceof ImgError) throw e;
    throw new ImgError("Không đọc được ảnh");
  }
}

// Cat + thu ve 160x128 tren nen den (alpha ghep len den). Chi dung trong trinh duyet.
export function render(src, crop, frameIdx = 0) {
  const [x, y, w, h] = checkCrop(src, crop);
  const cv = new OffscreenCanvas(W, H);
  const ctx = cv.getContext("2d", { willReadFrequently: true });
  ctx.fillStyle = "#000";
  ctx.fillRect(0, 0, W, H);
  ctx.imageSmoothingEnabled = true;
  ctx.imageSmoothingQuality = "high";
  ctx.drawImage(src.frames[frameIdx].bitmap, x, y, w, h, 0, 0, W, H);
  return ctx.getImageData(0, 0, W, H).data;
}

export async function convert(src, crop) {
  checkCrop(src, crop);
  try {
    const single = src.frames.length === 1;
    const frames = src.frames.map((f, i) => ({ rgba: render(src, crop, i), delay: single ? 0 : f.delay }));
    return convertRendered(frames);
  } catch (e) {
    if (e instanceof ImgError) throw e;
    throw new ImgError("Không đọc được ảnh");
  }
}
