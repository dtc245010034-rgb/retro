import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { groupByTime, convertRendered, normDelay, checkCrop, ImgError, ERR_TOO_LONG } from "../js/conv.js";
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
  assert.equal(normDelay(11), 20 > 11 ? 20 : 11); assert.equal(normDelay(50), 50);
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

test("import conv.js khong dung API trinh duyet", () => {
  assert.equal(typeof ImageDecoder, "undefined");
});
