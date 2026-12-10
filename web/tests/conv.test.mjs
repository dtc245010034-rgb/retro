import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { createHash } from "node:crypto";
import { groupByTime, convertRendered, normDelay, checkCrop, checkLimits, imageInfo, load, ImgError, render, convert, ERR_CLOSED, ERR_TOO_LONG, ERR_BIG, ERR_UNREADABLE, ERR_NO_ANIM } from "../js/conv.js";
import { encode } from "../js/rv.js";
import { MAX_FILE, W, H } from "../js/rv.js";

const cases = JSON.parse(readFileSync(new URL("./fixtures/group_cases.json", import.meta.url), "utf8"));

cases.forEach((c, n) => {
  test("groupByTime khop Python, ca " + n + " (" + c.delays.length + " khung, k=" + c.k + ")", () => {
    const out = groupByTime(c.delays.map((delay, i) => ({ img: i, delay })), c.k);
    assert.deepEqual(out.map(o => [o.img, o.delay]), c.out);
  });
});

test("groupByTime giu tong thoi gian khi kha thi", () => {
  const d = [30, 5000, 40, 9000, 20, 20, 7000, 3000];
  const items = Array.from({ length: 320 }, (_, i) => ({ img: i, delay: d[i % 8] }));
  const out = groupByTime(items, 120);
  assert.ok(out.length <= 120 && out.every(o => o.delay <= 10000));
  assert.equal(out.reduce((s, o) => s + o.delay, 0), items.reduce((s, o) => s + o.delay, 0));
});

test("300 x 5 s: toi uu 120 khung x 10 s", () => {
  const out = groupByTime(Array.from({ length: 300 }, (_, i) => ({ img: i, delay: 5000 })), 120);
  assert.equal(out.length, 120);
  assert.equal(out.reduce((s, o) => s + o.delay, 0), 1_200_000);
});

test("normDelay nhu Python _delay", () => {
  assert.equal(normDelay(0), 100); assert.equal(normDelay(10), 100);
  assert.equal(normDelay(11), 20); assert.equal(normDelay(50), 50);
  assert.equal(normDelay(99999), 10000); assert.equal(normDelay(undefined), 100);
});

let seed = 99;
const rnd = () => (seed = (seed * 1103515245 + 12345) & 0x7fffffff) >> 8 & 255;
function noise() {
  const a = new Uint8ClampedArray(W * H * 4);
  for (let i = 0; i < a.length; i++) a[i] = i % 4 === 3 ? 255 : rnd();
  return a;
}

test("anh 1 khung: delay 0 trong file", () => {
  const out = convertRendered([{ rgba: new Uint8ClampedArray(W * H * 4).fill(255), delay: 0 }]);
  assert.equal(out.length < MAX_FILE, true);
  assert.deepEqual([...out.slice(0, 4)], [0x52, 0x56, 0x31, 0]);
  assert.equal(out[8] | (out[9] << 8), 1);          // 1 khung
  assert.equal(out[12] | (out[13] << 8), 0);        // delay 0
});

test("cau loi dung tung chu", () => {
  assert.equal(ERR_TOO_LONG, "Ảnh động quá dài hoặc quá nhiều chi tiết để nén vừa 1 MB. Hãy cắt ngắn GIF.");
});

test("nhieu khung nhiễu qua 1 MB, thoi gian khong du de gop: bao cau loi", () => {
  const frames = Array.from({ length: 40 }, () => ({ rgba: noise(), delay: 10000 }));
  assert.throws(() => convertRendered(frames), e => e instanceof ImgError && e.message === ERR_TOO_LONG);
  assert.equal(ERR_TOO_LONG, "Ảnh động quá dài hoặc quá nhiều chchi tiết để nén vừa 1 MB. Hãy cắt ngắn GIF.".replace("chchi", "chi"));
});

test("qua 1 MB nhung gop duoc: chia doi so khung toi khi vua", () => {
  const frames = Array.from({ length: 40 }, () => ({ rgba: noise(), delay: 100 }));
  const out = convertRendered(frames);
  assert.ok(out.length <= MAX_FILE);
  const n = out[8] | (out[9] << 8);
  assert.ok(n < 40 && n >= 1);
  // tong thoi gian giu nguyen
  let pos = 12, total = 0;
  for (let i = 0; i < n; i++) {
    total += out[pos] | (out[pos + 1] << 8);
    pos += 6 + (out[pos + 2] | (out[pos + 3] << 8) | (out[pos + 4] << 16) | (out[pos + 5] << 24));
  }
  assert.equal(total, 4000);
});

test("checkCrop kep vao anh, crop sai bao loi", () => {
  const src = { w: 100, h: 80 };
  assert.deepEqual(checkCrop(src, [-5, -5, 9999, 9999]), [0, 0, 100, 80]);
  assert.throws(() => checkCrop(src, ["a", 0, 1, 1]), ImgError);
});

// xorshift32, cung bo sinh voi make_fixtures.py
function* xs(seed) {
  let x = seed >>> 0;
  for (;;) {
    x = (x ^ (x << 13)) >>> 0; x = (x ^ (x >>> 17)) >>> 0; x = (x ^ (x << 5)) >>> 0;
    yield x;
  }
}
function expandFrame(gen, flatIdx) {
  const a = new Uint8ClampedArray(W * H * 4);
  for (let i = 0; i < W * H; i++) {
    let r, g, b;
    if (flatIdx !== undefined) { r = (flatIdx * 9) % 256; g = 3; b = 4; }
    else {
      const v = gen.next().value & 0xffff;
      const r5 = v >> 11, g6 = (v >> 5) & 63, b5 = v & 31;
      r = (r5 << 3) | (r5 >> 2); g = (g6 << 2) | (g6 >> 4); b = (b5 << 3) | (b5 >> 2);
    }
    a.set([r, g, b, 255], 4 * i);
  }
  return a;
}
const convCases = JSON.parse(readFileSync(new URL("./fixtures/convert_cases.json", import.meta.url), "utf8"));
for (const c of convCases) {
  test("convertRendered khop Python: " + c.name, () => {
    const gen = xs(2463534242);
    const frames = c.delays.map((delay, i) => ({ rgba: expandFrame(gen, c.flat ? i : undefined), delay }));
    if (c.error) {
      assert.throws(() => convertRendered(frames), e => e instanceof ImgError && e.message === c.error);
      return;
    }
    const out = convertRendered(frames);
    assert.equal(out.length, c.len);
    assert.equal(createHash("sha256").update(out).digest("hex"), c.sha256);
  });
}

test("max_frames: khong bao gio ra qua 120 khung; encode 121 khung bao loi", () => {
  const px = new Uint16Array(W * H);
  assert.throws(() => encode(Array.from({ length: 121 }, () => ({ px, delay: 100 }))));
  assert.doesNotThrow(() => encode(Array.from({ length: 120 }, () => ({ px, delay: 100 }))));
});

test("gioi han 1 MB: <= vua, +1 byte thi khong", () => {
  const frame = [{ rgba: expandFrame(xs(5)), delay: 0 }];
  const L = convertRendered(frame).length;
  assert.equal(convertRendered(frame, L).length, L);
  assert.throws(() => convertRendered(frame, L - 1), e => e instanceof ImgError && /phức tạp/.test(e.message));
});

test("checkLimits: bien 40 MP, 1000 khung, 120 MP", () => {
  assert.doesNotThrow(() => checkLimits(8000, 5000, 1));
  assert.throws(() => checkLimits(8000, 5001, 1), e => e.message === ERR_BIG);
  assert.doesNotThrow(() => checkLimits(100, 100, 1000));
  assert.throws(() => checkLimits(100, 100, 1001), e => e.message === ERR_BIG);
  assert.doesNotThrow(() => checkLimits(3000, 4000, 10));       // 120 MP
  assert.throws(() => checkLimits(3000, 4000, 11), e => e.message === ERR_BIG);
  assert.throws(() => checkLimits(0, 5, 1), e => e.message === ERR_UNREADABLE);
});

function be32(n) { return [n >>> 24, (n >>> 16) & 255, (n >>> 8) & 255, n & 255]; }
const pngHead = (w, h) => Uint8Array.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0, 0, 0, 13, 0x49, 0x48, 0x44, 0x52, ...be32(w), ...be32(h), 8, 2, 0, 0, 0]);
const gifHead = (w, h) => Uint8Array.from([...Buffer.from("GIF89a"), w & 255, w >> 8, h & 255, h >> 8, 0, 0, 0]);
const jpegHead = (w, h) => Uint8Array.from([0xff, 0xd8, 0xff, 0xe0, 0, 4, 0, 0, 0xff, 0xdb, 0, 3, 0, 0xff, 0xc0, 0, 11, 8, h >> 8, h & 255, w >> 8, w & 255, 1, 1, 0x11, 0]);
const webpX = (w, h, anim) => { const b = new Uint8Array(32); b.set(Buffer.from("RIFF")); b.set(Buffer.from("WEBP"), 8); b.set(Buffer.from("VP8X"), 12); b[20] = anim ? 2 : 0; const w1 = w - 1, h1 = h - 1; b.set([w1 & 255, (w1 >> 8) & 255, w1 >> 16, h1 & 255, (h1 >> 8) & 255, h1 >> 16], 24); return b; };

test("imageInfo: PNG, GIF, JPEG, WebP, va dinh dang la", () => {
  assert.deepEqual(imageInfo(pngHead(300, 200)), { type: "image/png", w: 300, h: 200, animated: false });
  assert.deepEqual(imageInfo(gifHead(40, 32)), { type: "image/gif", w: 40, h: 32, animated: null });
  assert.deepEqual(imageInfo(jpegHead(640, 480)), { type: "image/jpeg", w: 640, h: 480, animated: false });
  assert.deepEqual(imageInfo(webpX(321, 123, true)), { type: "image/webp", w: 321, h: 123, animated: true });
  assert.equal(imageInfo(webpX(5, 5, false)).animated, false);
  assert.equal(imageInfo(Uint8Array.from([0x42, 0x4d, ...new Array(40).fill(0)])), null);   // BMP
  assert.equal(imageInfo(new Uint8Array(3)), null);
});

const fakeFile = (bytes, type = "") => ({ type, size: bytes.length, arrayBuffer: async () => bytes.buffer.slice(bytes.byteOffset, bytes.byteOffset + bytes.length) });

test("load: anh qua lon bi tu choi truoc khi giai ma (khong co createImageBitmap)", async () => {
  await assert.rejects(load(fakeFile(pngHead(30000, 30000))), e => e instanceof ImgError && e.message === ERR_BIG);
  await assert.rejects(load(fakeFile(jpegHead(8000, 5001))), e => e.message === ERR_BIG);
});

test("load: dinh dang ngoai PNG/JPEG/GIF/WebP, file.type rong, bi tu choi", async () => {
  const bmp = Uint8Array.from([0x42, 0x4d, ...new Array(60).fill(0)]);
  await assert.rejects(load(fakeFile(bmp, "image/bmp")), e => e.message === ERR_UNREADABLE);
  await assert.rejects(load(fakeFile(bmp, "")), e => e.message === ERR_UNREADABLE);
});

test("load: GIF/WebP dong khi khong co ImageDecoder bao loi ro rang, du file.type rong", async () => {
  assert.equal(typeof ImageDecoder, "undefined");
  await assert.rejects(load(fakeFile(gifHead(40, 32), "")), e => e.message === ERR_NO_ANIM);
  await assert.rejects(load(fakeFile(webpX(40, 32, true), "")), e => e.message === ERR_NO_ANIM);
});

test("load: giai ma khung 0 loi thi dong decoder, render sau close bao ImgError", async () => {
  let closed = 0;
  class FakeDecoder {
    constructor() { this.completed = Promise.resolve(); this.tracks = { ready: Promise.resolve(), selectedTrack: { frameCount: 3 } }; }
    decode() { return Promise.reject(new Error("hong")); }
    close() { closed++; }
  }
  globalThis.ImageDecoder = FakeDecoder;
  try {
    await assert.rejects(load(fakeFile(gifHead(40, 32))), e => e instanceof ImgError && e.message === ERR_UNREADABLE);
    assert.equal(closed, 1);
    const dead = { w: 40, h: 32, n: 3, first: null, dec: null };
    await assert.rejects(render(dead, [0, 0, 40, 32], 1), e => e instanceof ImgError && e.message === ERR_CLOSED);
    await assert.rejects(render(dead, [0, 0, 40, 32], 0), e => e instanceof ImgError && e.message === ERR_CLOSED);
    await assert.rejects(convert(dead, [0, 0, 40, 32]), e => e instanceof ImgError && e.message === ERR_CLOSED);
    const still = { w: 40, h: 32, n: 1, first: null, dec: null };
    await assert.rejects(convert(still, [0, 0, 40, 32]), e => e.message === ERR_CLOSED);
  } finally {
    delete globalThis.ImageDecoder;
  }
});
