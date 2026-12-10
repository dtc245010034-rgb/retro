// Dinh dang RV1, port tung dong tu pc_app/retro/rv.py. Chay duoc ca trinh duyet lan Node.
export const W = 160, H = 128, MAX_FRAMES = 120, MAX_FILE = 1048576;
export const NPIX = W * H;
export const MIN_DELAY = 20, MAX_DELAY = 10000;

// RGBA (W*H*4) -> RGB565, lam tron gan nhat, khong dither, bo qua alpha.
export function toRgb565(rgba) {
  if (rgba.length !== NPIX * 4) throw new Error("anh phai la " + W + "x" + H);
  const out = new Uint16Array(NPIX);
  for (let i = 0; i < NPIX; i++) {
    const r = rgba[4 * i], g = rgba[4 * i + 1], b = rgba[4 * i + 2];
    out[i] = ((((r * 31 + 127) / 255) | 0) << 11) | ((((g * 63 + 127) / 255) | 0) << 5) | (((b * 31 + 127) / 255) | 0);
  }
  return out;
}

class Buf {
  constructor() { this.a = new Uint8Array(4096); this.n = 0; }
  grow(k) {
    if (this.n + k <= this.a.length) return;
    let c = this.a.length * 2;
    while (c < this.n + k) c *= 2;
    const b = new Uint8Array(c);
    b.set(this.a.subarray(0, this.n));
    this.a = b;
  }
  u8(v) { this.grow(1); this.a[this.n++] = v; }
  u16(v) { this.grow(2); this.a[this.n++] = v & 255; this.a[this.n++] = v >> 8; }
  u32(v) { this.grow(4); for (let s = 0; s < 32; s += 8) this.a[this.n++] = (v >>> s) & 255; }
  bytes() { return this.a.subarray(0, this.n); }
}

function encodeFrame(cur, prev, out) {
  let i = 0;
  while (i < NPIX) {
    if (cur[i] === prev[i]) {
      let j = i;
      while (j < NPIX && j - i < 64 && cur[j] === prev[j]) j++;
      out.u8(j - i - 1);
      i = j;
      continue;
    }
    const v = cur[i];
    let j = i + 1;
    while (j < NPIX && j - i < 64 && cur[j] === v) j++;
    if (j - i >= 2) {
      out.u8(0x40 | (j - i - 1));
      out.u16(v);
      i = j;
      continue;
    }
    j = i + 1;
    while (j < NPIX && j - i < 128) {
      if (cur[j] === prev[j]) break;
      if (j + 2 < NPIX && cur[j] === cur[j + 1] && cur[j] === cur[j + 2]) break;
      j++;
    }
    out.u8(0x80 | (j - i - 1));
    for (let k = i; k < j; k++) out.u16(cur[k]);
    i = j;
  }
}

// frames: [{px: Uint16Array(20480), delay}] -> Uint8Array RV1
export function encode(frames) {
  const n = frames.length;
  if (n < 1 || n > MAX_FRAMES) throw new Error("so khung phai tu 1 den " + MAX_FRAMES);
  for (const { px, delay } of frames) {
    if (px.length !== NPIX) throw new Error("moi khung phai dai " + NPIX * 2 + " byte");
    if (n === 1) {
      if (delay !== 0 && !(delay >= MIN_DELAY && delay <= MAX_DELAY)) throw new Error("delay anh tinh phai la 0 hoac " + MIN_DELAY + ".." + MAX_DELAY);
    } else if (!(delay >= MIN_DELAY && delay <= MAX_DELAY)) {
      throw new Error("delay phai trong " + MIN_DELAY + ".." + MAX_DELAY + " ms");
    }
  }
  const out = new Buf();
  out.u8(0x52); out.u8(0x56); out.u8(0x31); out.u8(0);
  out.u16(W); out.u16(H); out.u16(n); out.u16(0);
  let prev = new Uint16Array(NPIX);
  for (const { px, delay } of frames) {
    const body = new Buf();
    encodeFrame(px, prev, body);
    out.u16(delay);
    out.u32(body.n);
    out.grow(body.n);
    out.a.set(body.bytes(), out.n);
    out.n += body.n;
    prev = px;
  }
  return out.bytes().slice();
}
