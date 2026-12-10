import test from "node:test";
import assert from "node:assert/strict";
import { sendImage, SendError, LOST, BUSY, cleanName, crc32, CHUNK } from "../js/upload.js";
import { DockError, BleTimeout, BleDown } from "../js/ble.js";

const data = n => Uint8Array.from({ length: n }, (_, i) => (i * 7) & 255);
const de = (err, extra) => new DockError(Object.assign({ ok: false, err }, extra));

// dock gia o muc lenh: handler(cmd, args, log) tra object hoac nem loi
function link(handler) {
  const log = [];
  return { connected: true, log, async cmd(name, args = {}) { log.push({ ...args, name }); return handler(name, args, log); } };
}

test("gui tron ven, tien do tang dan toi 100", async () => {
  const buf = [];
  const l = link((n, a) => {
    if (n === "img_chunk") { buf.push(...Buffer.from(a.data, "base64")); return { have: buf.length }; }
    if (n === "img_end") return { file: 4 };
    return {};
  });
  const d = data(2500), seen = [];
  assert.equal(await sendImage(l, d, "Ảnh", p => seen.push(p)), 4);
  assert.deepEqual(Buffer.from(buf), Buffer.from(d));
  assert.equal(l.log[0].crc, crc32(d));
  assert.equal(seen[0], 0); assert.equal(seen.at(-1), 100);
  assert.ok(seen.every((v, i) => !i || v > seen[i - 1]));
});

test("loi offset: tiep tu have", async () => {
  let hit = false, have = 0;
  const l = link((n, a) => {
    if (n === "img_chunk") {
      if (a.off === CHUNK && !hit) { hit = true; throw de("offset", { have: 0 }); }
      assert.equal(a.off, have);
      have = a.off + Buffer.from(a.data, "base64").length; return { have };
    }
    if (n === "img_end") return { file: 1 };
    return {};
  });
  // hit xay ra khi off=1024 -> dock bao have=0 -> gui lai tu 0
  have = 0;
  const orig = l.cmd;
  l.cmd = async (n, a) => { if (n === "img_chunk" && a.off === 0 && hit) have = 0; return orig(n, a); };
  assert.equal(await sendImage(l, data(3000), "a"), 1);
  assert.equal(l.log.filter(x => x.name === "img_chunk").map(x => x.off).join(), "0,1024,0,1024,2048");
});

test("het gio mot lan thi thu lai, hai lan thi mat ket noi va abort", async () => {
  let fails = 0;
  let l = link((n, a) => {
    if (n === "img_chunk" && fails++ < 1) throw new BleTimeout();
    if (n === "img_chunk") return { have: a.off + Buffer.from(a.data, "base64").length };
    if (n === "img_end") return { file: 2 };
    return {};
  });
  assert.equal(await sendImage(l, data(100), "a"), 2);
  l = link(n => { if (n === "img_chunk") throw new BleTimeout(); return {}; });
  await assert.rejects(sendImage(l, data(100), "a"), e => e instanceof SendError && e.message === LOST);
  assert.equal(l.log.at(-1).name, "img_abort");
});

test("busy khi bat dau: bao dung chu, khong abort", async () => {
  const l = link(n => { if (n === "img_begin") throw de("busy"); return {}; });
  await assert.rejects(sendImage(l, data(10), "a"), e => e.message === BUSY);
  assert.deepEqual(l.log.map(x => x.name), ["img_begin"]);
});

test("loi dock giua chung: abort; mat ket noi: khong abort duoc", async () => {
  let l = link(n => { if (n === "img_chunk") throw de("no space"); return {}; });
  await assert.rejects(sendImage(l, data(10), "a"), e => e.message === "Dock hết chỗ chứa ảnh");
  assert.equal(l.log.at(-1).name, "img_abort");
  l = link(n => { if (n === "img_chunk") { l.connected = false; throw new BleDown(); } return {}; });
  await assert.rejects(sendImage(l, data(10), "a"), e => e.message === LOST);
  assert.equal(l.log.at(-1).name, "img_chunk");
});

test("offset lien tuc khong tien: bo cuoc", async () => {
  const l = link(n => { if (n === "img_chunk") throw de("offset", { have: 0 }); return {}; });
  await assert.rejects(sendImage(l, data(10), "a"), e => /sai thứ tự/.test(e.message));
  assert.equal(l.log.at(-1).name, "img_abort");
});

test("cleanName giong ban Python", () => {
  assert.equal(cleanName("  Ảnh   đẹp!! 日本 (1).png"), "Ảnh đẹp (1).png");
  assert.equal(cleanName("日本"), "Ảnh");
  assert.equal(cleanName("a".repeat(60)).length, 40);
});
