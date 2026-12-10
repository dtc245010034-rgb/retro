// Trang dien thoai: noi dock qua BLE, chon anh, cat khung, gui, quan ly danh sach.
import { DockBle, DockError, BleDown, BleTimeout } from "./ble.js";
import { sendImage, SendError, dockMsg, LOST, ERRS } from "./upload.js";
import { load, close, render, convert, ImgError } from "./conv.js";

const $ = s => document.querySelector(s);
const esc = s => String(s).replace(/[&<>"']/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
const ASPECT = 160 / 128;

const dock = new DockBle();
const S = { up: false, connecting: false, sending: false, loading: false, acting: false, del: null, items: [], total: 0, used: 0, src: null, name: "", crop: { x: 0, y: 0, z: 1 }, seq: 0, timer: null, loadSeq: 0 };
const tnow = () => (typeof performance !== "undefined" ? performance.now() : Date.now());

function say(id, msg, err) {
  const e = $("#" + id);
  e.textContent = msg || "";
  e.classList.toggle("err", !!err);
}

function errMsg(e, act) {
  if (act && e instanceof DockError && !(e.err in ERRS)) return "Dock không thực hiện được lệnh này";
  return errMsg0(e);
}
function errMsg0(e) {
  if (e instanceof SendError || e instanceof ImgError) return e.message;
  if (e instanceof DockError) return dockMsg(e.err);
  if (e instanceof BleDown) return e.message;
  if (e instanceof BleTimeout) return "Dock không trả lời, hãy thử lại";
  return "Có lỗi, hãy thử lại";
}

const fmtSize = n => n >= 1048576 ? (n / 1048576).toFixed(1).replace(".", ",") + " MB" : Math.max(1, Math.round(n / 1024)) + " KB";

// ---------- khung cat (cung cong thuc voi app PC) ----------
function cropWH() { const s = S.src, w0 = s.w / s.h >= ASPECT ? s.h * ASPECT : s.w; return [w0 / S.crop.z, w0 / S.crop.z / ASPECT]; }
function getCrop() { const [w, h] = cropWH(); return [Math.round(S.crop.x), Math.round(S.crop.y), Math.round(w), Math.round(h)]; }
function cropClamp() {
  const [w, h] = cropWH(), c = S.crop;
  c.x = Math.max(0, Math.min(S.src.w - w, c.x)); c.y = Math.max(0, Math.min(S.src.h - h, c.y));
}
function cropLayout() {
  if (!S.src) return;
  const img = $("#csrc"), k = img.clientWidth / S.src.w, [w, h] = cropWH(), win = $("#cwin");
  if (!k) return;
  win.style.left = S.crop.x * k + "px"; win.style.top = S.crop.y * k + "px";
  win.style.width = w * k + "px"; win.style.height = h * k + "px";
}
function cropChanged() { cropClamp(); cropLayout(); clearTimeout(S.timer); S.timer = setTimeout(preview, 100); }

async function preview() {
  const my = ++S.seq, src = S.src;
  if (!src) return;
  try {
    const rgba = await render(src, getCrop(), 0);
    if (my !== S.seq || src !== S.src) return;
    const cv = $("#prev");
    cv.getContext("2d").putImageData(new ImageData(new Uint8ClampedArray(rgba), 160, 128), 0, 0);
  } catch (e) {
    if (my === S.seq) say("pmsg", errMsg(e), true);
  }
}

async function pickFile(f) {
  if (!f) return;
  if (S.sending || S.loading) return;
  const my = ++S.loadSeq;
  S.loading = true; update();
  say("pmsg", "Đang đọc ảnh…");
  let src;
  try { src = await load(f); }
  catch (e) { S.loading = false; update(); if (my === S.loadSeq) say("pmsg", errMsg(e), true); return; }
  S.loading = false;
  if (my !== S.loadSeq || S.sending) { close(src); update(); return; }
  say("pmsg", "");
  ++S.seq;
  if (S.src) { close(S.src); URL.revokeObjectURL($("#csrc").src); }
  S.src = src;
  S.name = (f.name || "").replace(/\.[^.]*$/, "").normalize("NFC") || "Ảnh";
  S.crop.z = 1;
  const [w, h] = cropWH();
  S.crop.x = (src.w - w) / 2; S.crop.y = (src.h - h) / 2;
  $("#zoom").value = 100;
  $("#zoomlab").textContent = "Phóng to: 100%";
  $("#csrc").src = URL.createObjectURL(f);
  $("#cname").textContent = `${S.name}, ${src.w}×${src.h}${src.n > 1 ? ", " + src.n + " khung" : ""}`;
  $("#crop").hidden = false;
  update();
  preview();
}

// ---------- danh sach ----------
function renderList() {
  $("#free").textContent = S.up && S.total ? `Còn ${fmtSize(Math.max(0, S.total - S.used))} trên ${fmtSize(S.total)}` : "";
  S.renderAt = tnow();
  const off = !S.up || S.sending || S.acting, L = S.items;
  $("#list").innerHTML = L.length ? L.map((x, i) => `<li><div class="nm"><b>${esc(x.name || "Không tên")}</b><span class="small muted">${Number(x.frames) > 1 ? Number(x.frames) + " khung" : "Ảnh tĩnh"}, ${esc(fmtSize(Number(x.size)))}</span></div>
    <div class="acts"><button type="button" class="lnk" data-mv="-1" data-i="${i}" aria-label="Lên, ${esc(x.name || "Không tên")}" ${off || i === 0 ? "disabled" : ""}>Lên</button><button type="button" class="lnk" data-mv="1" data-i="${i}" aria-label="Xuống, ${esc(x.name || "Không tên")}" ${off || i === L.length - 1 ? "disabled" : ""}>Xuống</button>${S.del === Number(x.file) ? `<button type="button" class="lnk bad" data-delok="${Number(x.file)}" aria-label="Xóa thật ${esc(x.name || "Không tên")}" ${off ? "disabled" : ""}>Xóa thật?</button><button type="button" class="lnk" data-delno="1">Hủy</button>` : `<button type="button" class="lnk bad" data-del="${Number(x.file)}" aria-label="Xóa ${esc(x.name || "Không tên")}" ${off ? "disabled" : ""}>Xóa</button>`}</div></li>`).join("")
    : `<li class="empty">${S.up ? "Chưa có ảnh nào." : "Chưa nối dock."}</li>`;
}

function update() {
  $("#connect").disabled = S.up || S.connecting || !DockBle.supported();
  $("#connect").textContent = S.up ? "Đã nối dock" : S.connecting ? "Đang nối…" : "Nối dock";
  $("#pick").disabled = !S.up || S.sending || S.loading;
  $("#send").disabled = !S.up || !S.src || S.sending || S.loading;
  $("#send").textContent = S.sending ? "Đang gửi…" : "Gửi lên dock";
  renderList();
}

async function refresh() {
  try {
    const r = await dock.cmd("img_list", {}, 5000);
    S.items = Array.isArray(r.items) ? r.items : []; S.total = r.total || 0; S.used = r.used || 0;
  } catch (e) { say("status", errMsg(e), true); }
  update();
}

// ---------- ket noi ----------
dock.onclose = () => {
  S.up = false; S.connecting = false; S.del = null;
  S.items = [];
  say("status", S.sending ? LOST + ". Bấm Nối dock để nối lại." : "Mất kết nối dock. Bấm Nối dock để nối lại.", true);
  update();
};

async function connect() {
  if (S.up || S.connecting) return;
  S.connecting = true; say("status", ""); update();
  try {
    await dock.connect();
    S.up = true;
    await dock.cmd("hello", {}, 5000);
    say("status", "Đã nối dock.");
  } catch (e) {
    S.up = dock.connected;
    const name = e && e.name;
    say("status", name === "NotFoundError" ? "Chưa chọn dock nào." : name === "SecurityError" || name === "NotAllowedError" ? "Không có quyền dùng Bluetooth." : /pair|auth|encrypt/i.test(String(e && e.message)) ? "Ghép đôi không thành công, hãy thử lại." : errMsg(e), true);
  }
  S.connecting = false;
  update();
  if (S.up) await refresh();
}

async function send() {
  if (!S.src || S.sending || S.loading || !S.up) return;
  const src = S.src, name = S.name, crop = getCrop();   // giu ban sao: pick moi khong duoc doi/dong anh dang gui
  S.sending = true; S.del = null; say("smsg", ""); $("#barw").hidden = false; $("#bar").style.width = "0"; update();
  try {
    const data = await convert(src, crop);
    await sendImage(dock, data, name, p => { $("#bar").style.width = p + "%"; $("#send").textContent = `Đang gửi… ${p}%`; });
    say("smsg", "Đã gửi xong.");
  } catch (e) { say("smsg", errMsg(e), true); $("#barw").hidden = true; }
  S.sending = false;
  update();
  if (S.up) await refresh();
}

// Nut Lên/Xuống/Xóa thật chi nhan sau khi danh sach da ve xong FRESH_MS: cham doi khong gui thu tu/xoa cu
// (nut moi ve o cung cho tren danh sach vua doi, hoac 'Xóa thật?' hien ngay duoi ngon tay vua bam 'Xóa').
const FRESH_MS = 300;
async function act(fn) {
  if (S.acting) return;
  S.acting = true; S.del = null; update();
  try { await fn(); say("smsg", ""); } catch (e) { say("smsg", errMsg(e, true), true); }
  if (S.up) await refresh();
  S.acting = false; update();
}

$("#list").addEventListener("click", e => {
  const b = e.target.closest("button");
  if (!b || b.disabled || S.acting || S.sending) return;
  const fresh = tnow() - (S.renderAt || 0) >= FRESH_MS;
  if ((b.dataset.delok || b.dataset.mv) && !fresh) return;
  if (b.dataset.del) { S.del = +b.dataset.del; renderList(); }
  else if (b.dataset.delno) { S.del = null; renderList(); }
  else if (b.dataset.delok) {
    const file = +b.dataset.delok;
    act(() => dock.cmd("img_del", { file }, 5000));
  } else if (b.dataset.mv) {
    const ids = S.items.map(x => x.file), i = +b.dataset.i, j = i + +b.dataset.mv;
    if (j < 0 || j >= ids.length) return;
    [ids[i], ids[j]] = [ids[j], ids[i]];
    act(() => dock.cmd("img_order", { files: ids }, 5000));
  }
});

$("#connect").onclick = connect;
$("#send").onclick = send;
$("#pick").onclick = () => $("#file").click();
$("#file").onchange = e => { const inp = e.target, f = inp.files[0]; inp.value = ""; pickFile(f); };
$("#csrc").addEventListener("load", cropLayout);
addEventListener("resize", cropLayout);
$("#zoom").oninput = e => {
  if (!S.src) return;
  const [w, h] = cropWH(), cx = S.crop.x + w / 2, cy = S.crop.y + h / 2;
  S.crop.z = +e.target.value / 100;
  const [w2, h2] = cropWH(); S.crop.x = cx - w2 / 2; S.crop.y = cy - h2 / 2;
  $("#zoomlab").textContent = `Phóng to: ${Math.round(S.crop.z * 100)}%`;
  cropChanged();
};
(() => {
  const win = $("#cwin"); let drag = null;
  win.addEventListener("pointerdown", e => {
    if (!S.src) return;
    drag = { sx: e.clientX, sy: e.clientY, x: S.crop.x, y: S.crop.y, k: $("#csrc").clientWidth / S.src.w };
    win.setPointerCapture(e.pointerId); win.focus(); e.preventDefault();
  });
  win.addEventListener("pointermove", e => {
    if (!drag) return;
    S.crop.x = drag.x + (e.clientX - drag.sx) / drag.k; S.crop.y = drag.y + (e.clientY - drag.sy) / drag.k; cropChanged();
  });
  const end = () => { drag = null; };
  win.addEventListener("pointerup", end); win.addEventListener("pointercancel", end);
  win.addEventListener("keydown", e => {
    const step = { ArrowLeft: [-1, 0], ArrowRight: [1, 0], ArrowUp: [0, -1], ArrowDown: [0, 1] }[e.key];
    if (!step || !S.src) return;
    const [w, h] = cropWH(); e.preventDefault();
    S.crop.x += step[0] * w * .05; S.crop.y += step[1] * h * .05; cropChanged();
  });
})();

if (!DockBle.supported()) say("status", window.isSecureContext === false ? "Trang phải mở bằng https để dùng Bluetooth" : "Cần Chrome trên Android", true);
update();
