// Noi dock qua Web Bluetooth: ghep dong JSON tu notify, doi chieu id, xep hang ghi, thu lai khi "in progress".
export const SVC = "7e1a0001-5c3b-4e6a-9a59-2f1c0d0e0a01";
export const RX = "7e1a0002-5c3b-4e6a-9a59-2f1c0d0e0a01";
export const TX = "7e1a0003-5c3b-4e6a-9a59-2f1c0d0e0a01";
export const PKT = 244, RETRY_MS = 5, RETRY_MAX = 200;   // chi ngu khi Chrome bao "in progress"; ghi binh thuong khong ngu

export class BleDown extends Error {
  constructor(msg = "Mất kết nối dock") { super(msg); this.name = "BleDown"; }
}
export class BleTimeout extends Error {
  constructor() { super("Dock không trả lời"); this.name = "BleTimeout"; }
}
export class DockError extends Error {
  constructor(reply) { super(String(reply && reply.err)); this.name = "DockError"; this.err = reply && reply.err; this.reply = reply || {}; }
}

const sleep = ms => new Promise(r => setTimeout(r, ms));
const inProgress = e => /already in progress/i.test(String((e && e.message) || e));

export class DockBle {
  constructor(bluetooth = (typeof navigator !== "undefined" ? navigator.bluetooth : undefined)) {
    this.bt = bluetooth;
    this.onclose = null;
    this.connected = false;
    this.dev = null; this.rx = null; this.tx = null;
    this.pending = new Map();
    this.pipeline = 4;   // so img_chunk cho phep bay cung luc (upload.js)
    this.retries = 0;    // so lan gap "in progress" (de do)
    this.nextId = 1;
    this.chain = Promise.resolve();
    this.dec = new TextDecoder();
    this.buf = "";
    this._gen = 0;
    this._onDisc = () => this._down();
    this._onVal = e => this._notify(e.target.value);
  }

  static supported() { return typeof navigator !== "undefined" && !!navigator.bluetooth; }

  async connect() {
    if (!this.bt) throw new BleDown("Cần Chrome trên Android");
    const dev = await this.bt.requestDevice({ filters: [{ name: "Retro" }], optionalServices: [SVC] });
    const gen = ++this._gen;
    this.dev = dev;
    dev.addEventListener("gattserverdisconnected", this._onDisc);
    try {
      const srv = await dev.gatt.connect();
      const svc = await srv.getPrimaryService(SVC);
      this.rx = await svc.getCharacteristic(RX);
      this.tx = await svc.getCharacteristic(TX);
      this.tx.addEventListener("characteristicvaluechanged", this._onVal);
      await this.tx.startNotifications();   // o day dien thoai hoi ma ghep
    } catch (e) {
      if (gen === this._gen) this._cleanup(false);
      try { if (dev.gatt && dev.gatt.connected) dev.gatt.disconnect(); } catch (_) { /* da ngat */ }
      throw e;
    }
    if (gen !== this._gen || this.dev !== dev) throw new BleDown();   // ngat ngay trong luc dang khoi tao
    this.dec = new TextDecoder(); this.buf = "";
    this.connected = true;
  }

  disconnect() {
    const d = this.dev;
    this._cleanup(true);
    try { if (d && d.gatt && d.gatt.connected) d.gatt.disconnect(); } catch (_) { /* da ngat */ }
  }

  _cleanup(fire) {
    const was = this.connected;
    this.connected = false;
    if (this.dev) this.dev.removeEventListener("gattserverdisconnected", this._onDisc);
    if (this.tx) this.tx.removeEventListener("characteristicvaluechanged", this._onVal);
    this.dev = this.rx = this.tx = null;
    for (const p of this.pending.values()) { clearTimeout(p.timer); p.reject(new BleDown()); }
    this.pending.clear();
    if (fire && was && this.onclose) this.onclose();
  }

  _down() {
    if (!this.dev) return;
    this._cleanup(true);
  }

  _notify(dv) {
    this.buf += this.dec.decode(new Uint8Array(dv.buffer, dv.byteOffset, dv.byteLength), { stream: true });
    let i;
    while ((i = this.buf.indexOf("\n")) >= 0) {
      const line = this.buf.slice(0, i).trim();
      this.buf = this.buf.slice(i + 1);
      if (!line) continue;
      let r;
      try { r = JSON.parse(line); } catch (_) { continue; }
      const p = r && this.pending.get(r.id);
      if (!p) continue;   // su kien khong kem id hoac tra loi muon
      this.pending.delete(r.id);
      clearTimeout(p.timer);
      if (r.ok === false) p.reject(new DockError(r)); else p.resolve(r);
    }
  }

  async _write(bytes) {
    for (let n = 0; ; n++) {
      if (!this.rx) throw new BleDown();
      try { await this.rx.writeValueWithoutResponse(bytes); return; }
      catch (e) {
        if (!inProgress(e)) { if (!this.connected) throw new BleDown(); throw e; }
        if (n >= RETRY_MAX) throw e;
        this.retries++;
        await sleep(RETRY_MS);
      }
    }
  }

  _enqueue(fn) {
    const run = this.chain.then(fn, fn);
    this.chain = run.catch(() => {});
    return run;
  }

  cmd(name, args = {}, timeoutMs = 5000) {
    if (!this.connected) return Promise.reject(new BleDown());
    const id = this.nextId++;
    const bytes = new TextEncoder().encode(JSON.stringify({ id, cmd: name, ...args }) + "\n");
    const reply = new Promise((resolve, reject) => {
      const timer = setTimeout(() => { this.pending.delete(id); reject(new BleTimeout()); }, timeoutMs);
      this.pending.set(id, { resolve, reject, timer });
    });
    reply.catch(() => {});
    const sent = this._enqueue(async () => {
      if (!this.pending.has(id)) return;   // da het gio hoac mat ket noi truoc khi toi luot
      for (let o = 0; o < bytes.length; o += PKT) await this._write(bytes.subarray(o, o + PKT));
    });
    sent.catch(e => {
      const p = this.pending.get(id);
      if (p) { this.pending.delete(id); clearTimeout(p.timer); p.reject(e); }
      // ghi hong giua chung co the de dock giu nua dong: ngat de dong bo lai
      if (!(e instanceof BleDown) && this.connected) this.disconnect();
    });
    return reply;
  }
}
