import test from "node:test";
import assert from "node:assert/strict";
import { DockBle, BleDown, BleTimeout, DockError, PKT, RETRY_MAX } from "../js/ble.js";

// Dock gia: ghi vao rx -> ghep dong -> tra loi qua tx theo cach do test chon.
function fake({ replies = null, failWrites = 0, failConnectAt = null } = {}) {
  const st = { writes: [], notifs: [], lis: [], dis: [], disconnected: 0, connected: false, failWrites };
  const enc = new TextEncoder(), dec = new TextDecoder();
  let acc = "";
  const emit = bytes => { for (const l of st.lis) l({ target: { value: new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength) } }); };
  st.emit = emit;
  st.reply = obj => emit(enc.encode(JSON.stringify(obj) + "\n"));
  const rx = {
    async writeValueWithoutResponse(u8) {
      if (st.failWrites > 0) { st.failWrites--; throw new Error("GATT operation already in progress."); }
      if (st.hardFail) throw new Error("boom");
      assert.ok(u8.length <= PKT);
      st.writes.push(u8.length);
      acc += dec.decode(u8, { stream: true });
      let k;
      while ((k = acc.indexOf("\n")) >= 0) {
        const line = JSON.parse(acc.slice(0, k)); acc = acc.slice(k + 1);
        st.got = (st.got || []).concat(line);
        if (replies) replies(line, st);
      }
    },
  };
  const tx = {
    addEventListener(t, f) { st.lis.push(f); }, removeEventListener(t, f) { st.lis = st.lis.filter(x => x !== f); },
    async startNotifications() { if (failConnectAt === "notify") throw new Error("pair"); },
  };
  const svc = { async getCharacteristic(u) { return u.includes("0002") ? rx : tx; } };
  const dev = {
    gatt: {
      get connected() { return st.connected; },
      async connect() { st.connected = true; return { getPrimaryService: async () => svc }; },
      disconnect() { st.connected = false; st.disconnected++; for (const f of st.dis) f(); },
    },
    addEventListener(t, f) { st.dis.push(f); }, removeEventListener(t, f) { st.dis = st.dis.filter(x => x !== f); },
  };
  return { st, bt: { requestDevice: async () => dev } };
}

test("ghep dong: nhieu dong trong mot goi, dong cat giua ky tu UTF-8", async () => {
  const f = fake();
  const d = new DockBle(f.bt);
  await d.connect();
  const enc = new TextEncoder();
  const bytes = enc.encode(JSON.stringify({ id: 1, ok: true, name: "Ảnh đẹp ệ" }) + "\n" + JSON.stringify({ ev: 1 }) + "\n");
  // cat tung byte
  const p = d.cmd("x", {}, 1000);
  for (let i = 0; i < bytes.length; i++) f.st.emit(bytes.subarray(i, i + 1));
  const r = await p;
  assert.equal(r.name, "Ảnh đẹp ệ");
  // hai tra loi trong mot goi
  const a = d.cmd("a", {}, 1000), b = d.cmd("b", {}, 1000);
  await new Promise(r => setTimeout(r, 5));
  const two = enc.encode(JSON.stringify({ id: 2, ok: true, v: 1 }) + "\n" + JSON.stringify({ id: 3, ok: true, v: 2 }) + "\n");
  f.st.emit(two);
  assert.deepEqual([(await a).v, (await b).v], [1, 2]);
});

test("ok:false thanh DockError; tra loi muon sau het gio bi bo", async () => {
  const f = fake({ replies: (l, st) => { if (l.cmd === "bad") st.reply({ id: l.id, ok: false, err: "busy" }); } });
  const d = new DockBle(f.bt);
  await d.connect();
  await assert.rejects(d.cmd("bad", {}, 1000), e => e instanceof DockError && e.err === "busy");
  await assert.rejects(d.cmd("none", {}, 30), e => e instanceof BleTimeout);
  f.st.reply({ id: 2, ok: true });   // tra loi muon cua lenh da het gio
  const ok = d.cmd("ok", {}, 1000);
  f.st.reply({ id: 3, ok: true, z: 1 });
  assert.equal((await ok).z, 1);
});

test("goi <= 244 byte va dong dai duoc cat", async () => {
  const f = fake({ replies: (l, st) => st.reply({ id: l.id, ok: true }) });
  const d = new DockBle(f.bt);
  await d.connect();
  await d.cmd("img_chunk", { data: "A".repeat(1400) }, 1000);
  assert.ok(f.st.writes.length >= 6 && f.st.writes.every(n => n <= 244));
});

test("'already in progress' duoc thu lai, het RETRY_MAX lan thi loi va ngat", async () => {
  let f = fake({ failWrites: 3, replies: (l, st) => st.reply({ id: l.id, ok: true }) });
  let d = new DockBle(f.bt);
  await d.connect();
  await d.cmd("a", {}, 2000);
  assert.equal(f.st.failWrites, 0);
  assert.equal(d.retries, 3);
  f = fake({ failWrites: 1000 });
  d = new DockBle(f.bt);
  let closed = 0; d.onclose = () => closed++;
  await d.connect();
  await assert.rejects(d.cmd("a", {}, 5000), e => /in progress/.test(e.message));
  assert.equal(1000 - f.st.failWrites, RETRY_MAX + 1);
  assert.equal(closed, 1);          // ghi hong giua chung: ngat de dong bo lai
  assert.equal(d.connected, false);
});

test("connect that bai thi ngat GATT", async () => {
  const f = fake({ failConnectAt: "notify" });
  const d = new DockBle(f.bt);
  await assert.rejects(d.connect(), /pair/);
  assert.equal(f.st.connected, false);
  assert.equal(f.st.disconnected, 1);
  assert.equal(d.connected, false);
});

test("mat ket noi: lenh dang cho bi BleDown, goi onclose mot lan", async () => {
  const f = fake();
  const d = new DockBle(f.bt);
  let closed = 0; d.onclose = () => closed++;
  await d.connect();
  const p = d.cmd("a", {}, 5000);
  f.st.dis.forEach(fn => fn());
  await assert.rejects(p, BleDown);
  assert.equal(closed, 1);
  await assert.rejects(d.cmd("b"), BleDown);
});

test("duong ghi binh thuong khong ngu va khong dem thu lai", async () => {
  const f = fake({ replies: (l, st) => st.reply({ id: l.id, ok: true }) });
  const d = new DockBle(f.bt);
  await d.connect();
  const t0 = Date.now();
  for (let i = 0; i < 20; i++) await d.cmd("a", { pad: "x".repeat(600) }, 2000);
  assert.equal(d.retries, 0);
  assert.ok(Date.now() - t0 < 500);
  assert.equal(d.pipeline, 4);
});
