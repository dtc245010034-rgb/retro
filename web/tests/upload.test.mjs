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

// ---- pipeline (chi BLE): dock gia xu ly dong theo thu tu, tra loi bat dong bo
function pipeDock({ pipeline = 4, fail = null } = {}) {
  const st = { have: 0, buf: [], log: [], maxFly: 0, fly: 0 };
  const d = {
    connected: true, pipeline, st,
    async cmd(name, args = {}) {
      st.log.push({ name, off: args.off });
      if (name !== "img_chunk") return name === "img_end" ? { file: 3 } : {};
      st.fly++; st.maxFly = Math.max(st.maxFly, st.fly);
      await new Promise(r => setImmediate(r));   // tra loi tre: cho phep nhieu lenh cung bay
      st.fly--;
      const f = fail && fail(args, st);
      if (f === "timeout") { // dock da nhan nhung tra loi mat
        if (args.off === st.have) { const b = Buffer.from(args.data, "base64"); st.buf.push(...b); st.have += b.length; }
        throw new BleTimeout();
      }
      if (f === "drop") throw new BleTimeout();   // dock khong nhan
      if (args.off !== st.have) throw de("offset", { have: st.have });
      const b = Buffer.from(args.data, "base64");
      st.buf.push(...b); st.have += b.length;
      return { have: st.have };
    },
  };
  return d;
}

test("pipeline: toi da 4 chunk bay, du lieu dung va tien do tang dan", async () => {
  const d = pipeDock(), seen = [];
  const src = data(CHUNK * 10 + 77);
  assert.equal(await sendImage(d, src, "a", p => seen.push(p)), 3);
  assert.deepEqual(Buffer.from(d.st.buf), Buffer.from(src));
  assert.equal(d.st.maxFly, 4);
  assert.equal(seen.at(-1), 100);
  assert.ok(seen.every((v, i) => !i || v > seen[i - 1]));
});

test("pipeline: khong khai bao pipeline thi van stop-and-wait", async () => {
  const d = pipeDock({ pipeline: null });
  await sendImage(d, data(CHUNK * 5), "a");
  assert.equal(d.st.maxFly, 1);
});

test("pipeline: loi offset giua cua so, cho het roi tiep tu have xac nhan", async () => {
  let hit = false;
  // chunk off=2048 bi dock tu choi (offset) mot lan -> cac chunk sau no cung bi offset
  const d = pipeDock({ fail: (a, st) => { if (a.off === 2 * CHUNK && !hit) { hit = true; return "drop"; } } });
  // "drop" = timeout khong nhan: chunk 3,4,5 se bao offset have=2048; tiep tu 2048
  const src = data(CHUNK * 8);
  assert.equal(await sendImage(d, src, "a"), 3);
  assert.deepEqual(Buffer.from(d.st.buf), Buffer.from(src));
  const offs = d.st.log.filter(x => x.name === "img_chunk").map(x => x.off);
  assert.deepEqual(offs.slice(0, 7), [0, 1, 2, 3, 4, 5, 2].map(k => k * CHUNK));
  assert.equal(d.st.log.filter(x => x.name === "img_abort").length, 0);
});

test("pipeline: tra loi mat nhung dock da nhan -> tiep tu have cua chunk sau", async () => {
  let hit = false;
  const d = pipeDock({ fail: (a) => { if (a.off === CHUNK && !hit) { hit = true; return "timeout"; } } });
  const src = data(CHUNK * 6);
  assert.equal(await sendImage(d, src, "a"), 3);
  assert.deepEqual(Buffer.from(d.st.buf), Buffer.from(src));
  // chunk 1 da nhan, chunk 2..4 khop thu tu nen cung nhan; khong gui lai chunk da nhan
  const offs = d.st.log.filter(x => x.name === "img_chunk").map(x => x.off);
  assert.equal(new Set(offs).size, offs.length);
});

test("pipeline: loi dock that giua cua so thi dung va abort", async () => {
  const d = pipeDock();
  const orig = d.cmd;
  d.cmd = async (n, a) => { if (n === "img_chunk" && a.off === 2 * CHUNK) { await new Promise(r => setImmediate(r)); throw de("no space"); } return orig(n, a); };
  await assert.rejects(sendImage(d, data(CHUNK * 8), "a"), e => e.message === "Dock hết chỗ chứa ảnh");
  assert.equal(d.st.log.at(-1).name, "img_abort");
});

test("pipeline: offset lien tuc khong tien thi bo cuoc", async () => {
  const d = pipeDock({ fail: () => "drop" });
  await assert.rejects(sendImage(d, data(CHUNK * 6), "a"), e => e instanceof SendError);
});
