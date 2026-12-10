import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { toRgb565, encode, W, H } from "../js/rv.js";

const fx = n => new URL("./fixtures/" + n, import.meta.url);

for (const name of ["single", "single_flat", "five", "five_same", "mid_triple", "tail_triple"]) {
  test("encode khop byte voi Python: " + name, () => {
    const bin = readFileSync(fx(name + ".bin"));
    const { delays } = JSON.parse(readFileSync(fx(name + ".json"), "utf8"));
    const frames = delays.map((delay, i) => {
      const px = new Uint16Array(W * H);
      for (let k = 0; k < px.length; k++) px[k] = bin.readUInt16LE(i * px.length * 2 + 2 * k);
      return { px, delay };
    });
    const out = encode(frames);
    assert.deepEqual(Buffer.from(out), readFileSync(fx(name + ".rv")));
  });
}

test("toRgb565 mau co ban", () => {
  const rgba = new Uint8ClampedArray(W * H * 4);
  const set = (i, r, g, b) => { rgba.set([r, g, b, 255], 4 * i); };
  set(0, 255, 0, 0); set(1, 0, 255, 0); set(2, 0, 0, 255); set(3, 255, 255, 255); set(4, 128, 128, 128);
  const o = toRgb565(rgba);
  assert.equal(o[0], 0xF800); assert.equal(o[1], 0x07E0); assert.equal(o[2], 0x001F); assert.equal(o[3], 0xFFFF);
  // Python: (128*31+127)//255 = 16, (128*63+127)//255 = 32
  assert.equal(o[4], (16 << 11) | (32 << 5) | 16);
});

test("encode kiem tra dau vao nhu Python", () => {
  const px = new Uint16Array(W * H);
  assert.throws(() => encode([]));
  assert.throws(() => encode([{ px, delay: 5 }]));
  assert.throws(() => encode([{ px, delay: 0 }, { px, delay: 0 }]));
  assert.throws(() => encode([{ px: new Uint16Array(3), delay: 0 }]));
  assert.equal(encode([{ px, delay: 0 }]).length > 12, true);
});
