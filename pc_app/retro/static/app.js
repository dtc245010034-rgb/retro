'use strict';
// Giao diện Retro. JS thuần, chỉ gọi API cục bộ cùng nguồn (127.0.0.1). Mật khẩu Wi-Fi không lưu ở biến nào sau khi gửi.
const $ = (s, r = document) => r.querySelector(s), $$ = (s, r = document) => [...r.querySelectorAll(s)];
const ESC = {'&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;'};
const esc = s => String(s).replace(/[&<>"']/g, c => ESC[c]);
const sig = n => `<span class="sig" aria-hidden="true">${[6, 9, 12, 15].map((h, i) => `<i class="${i < n ? 'on' : ''}" style="height:${h}px"></i>`).join('')}</span>`;
const bars = r => r > -60 ? 4 : r > -70 ? 3 : r > -80 ? 2 : 1;
const neg = n => String(n).replace('-', '−');
const dec = (n, d = 1) => Number(n).toFixed(d).replace('.', ',');
const pad2 = n => String(n).padStart(2, '0');
const nfc = t => String(t).normalize('NFC').replace(/[\u0000-\u001f\u007f]/g, '').replace(/\s+/g, ' ').trim().slice(0, 40);

const S = {link: null, st: null, stAt: 0, fw: '', apps: [], installed: null, saved: [], scan: null, scanning: false,
  wfSel: null, geo: [], geoQ: '', log: [], bg: null, busy: {}};
const LEVELS = [20, 70, 130, 190, 255];
const THEMES = [{n: 'Rêu đêm', bg: '#1f2a1c', t: '#EDE6D3', a: '#B5CFA0', b: '#7FA66A'},
  {n: 'Kem sáng', bg: '#EDE6D3', t: '#1b2618', a: '#3d6a30', b: '#7FA66A'},
  {n: 'Hoàng hôn', bg: '#2a1f1c', t: '#EDE6D3', a: '#E8B07A', b: '#B5CFA0'}];
const WSTATE = {off: 'đang tắt', nosaved: 'chưa lưu mạng nào', connecting: 'đang nối', connected: 'đã nối', failed: 'không nối được'};
const WERR = {badpass: 'sai mật khẩu', noap: 'không thấy mạng này', other: 'lỗi khác'};

// gán innerHTML chỉ khi đổi, để không mất tiêu điểm bàn phím khi vẽ lại định kỳ
function setHtml(el, html) {if (el.dataset.h !== html) {el.dataset.h = html; el.innerHTML = html}}

// ---------- gọi API ----------
async function api(method, path, body) {
  const o = {method, headers: {}};
  if (body !== undefined) {o.headers['Content-Type'] = 'application/json'; o.body = JSON.stringify(body)}
  try {
    const r = await fetch(path, o);
    let d = null;
    try {d = await r.json()} catch (e) {}
    return {ok: r.ok, status: r.status, d: d || {}};
  } catch (e) {return {ok: false, status: 0, d: {err: 'net'}}}
}
function errText(r) {
  const e = r.d.err;
  if (r.status === 503 || e === 'link') return 'Mất kết nối dock, thử lại sau.';
  if (r.status === 504 || e === 'timeout') return 'Dock không trả lời kịp.';
  if (r.status === 0) return 'Không nối được app.';
  if (e === 'too_long' || e === 'name') return 'Tên quá dài.';
  return 'Dock không nhận giá trị này.';
}
function say(id, text, bad) {
  const e = $('#' + id); if (!e) return;
  e.textContent = text; e.classList.toggle('on', !!text); e.classList.toggle('err', !!bad);
}

// ---------- nhật ký (200 dòng, không nội dung thông báo) ----------
function logLine(level, text) {
  const d = new Date();
  S.log.push({t: `${pad2(d.getHours())}:${pad2(d.getMinutes())}:${pad2(d.getSeconds())}`, l: level, m: text});
  if (S.log.length > 200) S.log.splice(0, S.log.length - 200);
  renderLog();
}
function renderLog() {
  $('#lg').innerHTML = S.log.length ? S.log.map(x => `${x.t}  <span class="${x.l === 'WARN' ? 'w' : x.l === 'ERROR' ? 'e' : ''}">${x.l.padEnd(5)}</span> ${esc(x.m)}`).join('\n') : 'Chưa có sự kiện nào trong phiên này.';
  const lg = $('#lg'); lg.scrollTop = lg.scrollHeight;
  $('#ov-log').innerHTML = S.log.length ? S.log.slice(-5).reverse().map(x => `<li><time class="mono">${x.t.slice(0, 5)}</time><span class="brk">${esc(x.m)}</span></li>`).join('') : '<li class="none small muted">Chưa có gì trong phiên này.</li>';
}

// ---------- điều hướng ----------
const PAGES = ['tong-quan', 'thong-bao', 'thoi-tiet', 'man-cho', 'thiet-bi', 'cai-dat'];
const TITLES = {'tong-quan': 'Tổng quan', 'thong-bao': 'Thông báo', 'thoi-tiet': 'Thời tiết', 'man-cho': 'Màn chờ', 'thiet-bi': 'Thiết bị', 'cai-dat': 'Cài đặt'};
function show() {
  const id = PAGES.includes(location.hash.slice(1)) ? location.hash.slice(1) : PAGES[0];
  $$('.page').forEach(p => p.classList.toggle('on', p.id === 'p-' + id));
  $$('#nav a').forEach(a => {if (a.dataset.p === id) a.setAttribute('aria-current', 'page'); else a.removeAttribute('aria-current')});
  $('#main').scrollTop = 0; document.title = TITLES[id] + ', Retro';
  if (id === 'man-cho' && typeof loadIdle === 'function') loadIdle();
}
addEventListener('hashchange', show);

// ---------- trạng thái dock ----------
function dockEpoch() {return S.st && typeof S.st.epoch === 'number' ? S.st.epoch + (performance.now() - S.stAt) / 1000 : null}
function fmtClock(ep, mode) {
  const d = new Date((ep + 7 * 3600) * 1000), h = d.getUTCHours(), m = pad2(d.getUTCMinutes());
  return mode === 1 ? `${h % 12 || 12}:${m} ${h < 12 ? 'SA' : 'CH'}` : `${pad2(h)}:${m}`;
}
function fmtDate(ep) {
  const d = new Date((ep + 7 * 3600) * 1000);
  return `${['CN', 'T2', 'T3', 'T4', 'T5', 'T6', 'T7'][d.getUTCDay()]}, ${pad2(d.getUTCDate())}/${pad2(d.getUTCMonth() + 1)}`;
}
function fmtUp(s) {
  const h = Math.floor(s / 3600), m = Math.floor(s % 3600 / 60);
  return h ? `${h} giờ ${m} phút` : `${m} phút`;
}
const cfgOf = () => (S.st && S.st.cfg) || {};
const num = v => typeof v === 'number' && isFinite(v);

function setLink(up) {
  if (S.link === up) return;
  S.link = up;
  document.body.classList.toggle('nolink', !up);
  $('#lost').hidden = up;
  $$('[data-needs-link]').forEach(e => {e.disabled = !up; e.setAttribute('aria-disabled', String(!up))});
  if (!up) {S.st = null; S.scanning = false}
  renderAll();
  if (up) loadIdle();
}

async function pollStatus() {
  const r = await api('GET', '/api/status');
  if (r.ok && r.d.link) {
    S.st = r.d; S.stAt = performance.now();
    if (typeof r.d.fw === 'string') S.fw = r.d.fw;
    setLink(true); renderAll();
  } else if (r.d && r.d.link === false) setLink(false);
}

// ---------- 1. tổng quan ----------
function renderPreview() {
  const st = S.st, c = cfgOf(), th = THEMES[c.theme] || THEMES[0], pv = $('#pv');
  pv.style.cssText = `--db:${th.bg};--dt:${th.t};--da:${th.a}`;
  if (!st) {pv.innerHTML = '<div class="scr dk"><div class="dk-mid"><div class="dk-line dk-a">Mất kết nối</div><div class="dk-line">Đang thử lại</div></div></div>'; return}
  const ep = dockEpoch(), clk = ep === null ? '--:--' : fmtClock(ep, c.clock), date = ep === null ? '' : fmtDate(ep);
  const wx = st.wx && st.wx.valid ? st.wx : null, w = st.wifi || {};
  const temp = num(st.temp) ? `${dec(st.temp)}°C` : 'chưa đo', hum = num(st.hum) ? `${st.hum}%` : 'chưa đo';
  const unread = st.unread || 0;
  const wf = w.state === 'connected' ? sig(bars(w.rssi)) : '<span class="dk-line">Không Wi-Fi</span>';
  const P = {home: 'Trang chủ', weather: 'Thời tiết', notify: 'Thông báo', devices: 'Thiết bị', settings: 'Cài đặt'};
  let mid;
  if (st.idle) mid = `<div class="dk-big" style="text-align:center">${clk}</div><div class="dk-line" style="text-align:center">${esc(date)}</div>`;
  else if (st.page === 'weather') mid = `<div class="dk-line dk-a">${esc(wx ? wx.city : c.city || '')}</div><div class="dk-big">${wx ? wx.temp + '°' : '--'}</div><div class="dk-line">${esc(wx ? wx.desc : 'Chưa lấy được thời tiết')}</div>`;
  else if (st.page === 'notify') mid = `<div class="dk-big">${unread}</div><div class="dk-line">${unread ? 'chưa đọc' : 'không có thông báo mới'}</div>`;
  else if (st.page === 'devices') mid = '<div class="dk-line">Chưa có thiết bị</div>';
  else if (st.page === 'settings') mid = `<div class="dk-line">Bộ màu ${esc(th.n)}</div><div class="dk-line">Độ sáng ${LEVELS.findIndex(v => v >= c.brightness) + 1 || 5} trên 5</div>`;
  else mid = `<div class="dk-big">${clk}</div><div class="dk-line">${esc(date)}</div><div class="dk-line"><span class="dk-a">${temp}</span>, ẩm ${hum}</div><div class="dk-line">${wx ? esc(wx.city + ' ' + wx.temp + '°, ' + wx.desc) : 'Chưa có thời tiết'}</div>`;
  pv.innerHTML = `<div class="scr dk"><div class="dk-top"><span>${st.idle ? 'Màn chờ' : P[st.page] || 'Trang chủ'}</span>${wf}</div><div class="dk-mid">${mid}</div><div class="dk-foot"><span class="dk-line">${unread ? unread + ' chưa đọc' : ''}</span></div></div>`;
}
function renderOverview() {
  renderPreview();
  const st = S.st, w = (st && st.wifi) || {}, c = cfgOf();
  $('#side-foot').innerHTML = st ? `<b>Dock đã nối</b>USB${S.fw ? '<br>Firmware ' + esc(S.fw) : ''}` : '<b>Mất kết nối dock</b>Đang thử lại';
  if (!st) {
    $('#ov-conn').innerHTML = '<p class="stat"><span class="big">Mất kết nối dock</span></p><p class="stat muted">Cắm lại cáp USB, app sẽ tự nối lại.</p>';
    $('#ov-now').innerHTML = ''; return;
  }
  const ep = dockEpoch();
  let wl;
  if (w.state === 'connected') wl = `Wi-Fi ${esc(w.ssid)}<span style="margin:0 7px">${sig(bars(w.rssi))}</span><span class="mono">${neg(w.rssi)} dBm</span>`;
  else if (w.state === 'failed') wl = `Wi-Fi không nối được${WERR[w.err] ? ', ' + WERR[w.err] : ''}`;
  else wl = `Wi-Fi ${WSTATE[w.state] || 'chưa rõ'}`;
  $('#ov-conn').innerHTML = `<p class="stat"><span class="big">Dock nối qua USB</span></p>
   <p class="stat muted">921600 baud${S.fw ? ', firmware ' + esc(S.fw) : ''}</p>
   <p class="stat">${wl}</p>
   ${w.ip ? `<p class="stat muted">IP <span class="mono">${esc(w.ip)}</span>${num(st.heap) ? `, RAM trống ${Math.round(st.heap / 1024)} KB` : ''}${num(st.up) ? `, đã chạy ${fmtUp(st.up)}` : ''}</p>` : ''}
   ${ep !== null ? `<p class="stat muted">Giờ của dock <span class="mono">${fmtClock(ep, 0)}</span>, giờ Việt Nam</p>` : ''}`;
  const wx = st.wx && st.wx.valid ? st.wx : null, un = st.unread || 0;
  $('#ov-now').innerHTML = `<p class="stat">Trong phòng ${num(st.temp) ? `<span class="big" style="font-size:24px;margin-left:4px">${dec(st.temp)}°C</span>` : 'chưa đo được'}${num(st.hum) ? `, độ ẩm ${st.hum}%` : ''}</p>
   <p class="stat">${wx ? `Ngoài trời ${esc(wx.city)} ${wx.temp}°, ${esc(wx.desc)}` : 'Chưa lấy được thời tiết ngoài trời'}</p>
   <p class="stat" style="margin-top:12px;color:var(--warn);font-weight:700">${un ? un + ' thông báo chưa đọc' : 'Không có thông báo chưa đọc'}</p>`;
}

// ---------- 2. thông báo ----------
async function loadApps() {
  const r = await api('GET', '/api/apps');
  if (r.ok) {S.apps = r.d.apps || []; renderApps()}
}
function renderApps() {
  const a = S.apps;
  $('#tb-count').textContent = `${a.filter(x => x.enabled).length} trên ${a.length} app đang bật.`;
  renderInst();
  $('#tb-apps').innerHTML = a.length ? a.map((x, i) => `<li>
  <div class="grow"><b class="brk">${esc(x.name)}</b><span class="sub">${x.added_by_user ? 'Bạn tự thêm' : 'Tự hiện khi gửi thông báo lần đầu'}</span></div>
  <div class="tog ${x.enabled ? '' : 'sd'}" role="group" aria-label="Âm báo của ${esc(x.name)}" data-i="${i}"><button type="button" aria-pressed="${x.sound}" data-s="1">Kêu</button><button type="button" aria-pressed="${!x.sound}" data-s="0">Im</button></div>
  <label class="sw"><input type="checkbox" ${x.enabled ? 'checked' : ''} data-i="${i}" aria-label="Gửi thông báo của ${esc(x.name)} lên dock"><span></span></label>
  <button class="lnk dim" type="button" data-rm="${i}" aria-label="Bỏ ${esc(x.name)} khỏi danh sách">Bỏ</button></li>`).join('')
    : '<li class="small muted">Chưa có app nào. App gửi thông báo lần đầu sẽ hiện ở đây, hoặc bấm Thêm app.</li>';
}
const hasApp = n => S.apps.some(x => x.name.toLowerCase() === n.toLowerCase());
function renderInst() {
  const q = nfc($('#tb-q').value).toLowerCase(), all = S.installed;
  if (!all) {$('#tb-inst').innerHTML = '<li class="small muted">Đang đọc danh sách app…</li>'; return}
  const L = all.filter(x => !hasApp(x.name) && x.display.toLowerCase().includes(q));
  $('#tb-inst').innerHTML = L.length ? L.map((x, i) => `<li><span class="av" aria-hidden="true">${esc([...x.display][0] || '?')}</span><b class="grow brk">${esc(x.display)}</b><button class="lnk" type="button" data-add="${esc(x.name)}" aria-label="Thêm ${esc(x.display)}">Thêm</button></li>`).join('')
    : `<li class="small muted">${q ? 'Không có app nào khớp.' : 'Không còn app đã cài nào chưa có trong danh sách.'}</li>`;
}
async function addApp(raw) {
  const n = nfc(raw), m = $('#tb-msg');
  m.classList.add('on'); m.classList.remove('err');
  if (!n) {m.textContent = 'Nhập tên app trước.'; return false}
  if (hasApp(n)) {m.textContent = `${n} đã có trong danh sách.`; return false}
  const r = await api('POST', '/api/apps/add', {name: n});
  if (!r.ok) {m.classList.add('err'); m.textContent = r.d.err === 'name' ? 'Tên quá dài, rút ngắn lại.' : 'Không thêm được app.'; return false}
  m.textContent = `Đã thêm ${n}, đang bật, kêu.`; logLine('INFO', `Thêm app ${n}`);
  await loadApps(); return true;
}
async function putApp(x, patch) {
  const r = await api('POST', '/api/apps', {name: x.name, enabled: x.enabled, sound: x.sound, ...patch});
  if (r.ok) {Object.assign(x, patch); logLine('INFO', `${x.name}: ${x.enabled ? 'bật' : 'tắt'}, ${x.sound ? 'kêu' : 'im'}`)}
  renderApps();
}

// ---------- 3. thời tiết ----------
let geoTimer = null, geoSeq = 0;
function cutBytes(s, n) {
  let out = '', b = 0;
  for (const ch of s) {const k = new TextEncoder().encode(ch).length; if (b + k > n) break; out += ch; b += k}
  return out;
}
async function geoSearch(q) {
  q = nfc(q); S.geoQ = q;
  const seq = ++geoSeq;
  if (!q) {S.geo = []; $('#w-msg').textContent = 'Gõ tên thành phố hoặc huyện để tìm.'; renderGeo(); return}
  $('#w-msg').textContent = 'Đang tìm…';
  const r = await api('GET', '/api/geo?q=' + encodeURIComponent(q));
  if (seq !== geoSeq) return;
  if (!r.ok) {S.geo = []; $('#w-msg').textContent = 'Không tìm được, kiểm tra mạng của máy rồi thử lại.'; renderGeo(); return}
  S.geo = r.d.results || [];
  $('#w-msg').textContent = S.geo.length ? '' : 'Không tìm thấy khu vực nào.';
  renderGeo();
}
const isCur = g => { const c = cfgOf(); return num(c.lat) && Math.abs(c.lat - g.lat) < 0.01 && Math.abs(c.lon - g.lon) < 0.01 };
function renderGeo() {
  setHtml($('#w-res'), S.geo.map((x, i) => `<li><button type="button" role="radio" aria-checked="${isCur(x)}" data-i="${i}" data-needs-link ${S.link ? '' : 'disabled'}><span class="grow"><b style="font-weight:600;display:block">${esc(x.name)}</b><span class="small muted">${esc([x.admin1, x.country].filter(Boolean).join(', '))}</span></span><span class="small muted mono">${dec(x.lat, 2)}, ${dec(x.lon, 2)}</span></button></li>`).join(''));
}
function renderWeather() {
  const st = S.st, c = cfgOf(), wx = st && st.wx && st.wx.valid ? st.wx : null;
  renderGeo();
  $('#w-name').textContent = st ? (c.city || 'Chưa chọn khu vực') : 'Chưa nối dock';
  $('#w-meta').textContent = st && num(c.lat) ? `Tọa độ ${dec(c.lat, 2)}, ${dec(c.lon, 2)}. Múi giờ Việt Nam.` : '';
  $('#w-now').innerHTML = !st ? '' : wx ? `<p class="stat"><span class="big" style="font-size:30px">${wx.temp}°C</span></p><p class="stat">${esc(wx.desc)}</p><p class="stat muted">Cập nhật lúc ${esc(wx.updated)}</p>` : '<p class="stat muted">Dock chưa lấy được thời tiết.</p>';
}
async function pickPlace(i) {
  const g = S.geo[i]; if (!g) return;
  const r = await api('POST', '/api/dock/set', {lat: g.lat, lon: g.lon, city: cutBytes(g.name, 24)});
  if (r.ok) {logLine('INFO', `Đặt khu vực thời tiết: ${g.name}`); say('w-msg', `Đã đặt ${g.name} cho dock.`); await pollStatus()}
  else say('w-msg', errText(r), true);
}

// ---------- 6. cài đặt: Wi-Fi ----------
function wifiRows() {
  const w = (S.st && S.st.wifi) || {}, saved = new Set(S.saved), seen = new Map();
  for (const n of S.scan || []) if (!seen.has(n.ssid) || seen.get(n.ssid).rssi < n.rssi) seen.set(n.ssid, n);
  const rows = [...seen.values()].sort((a, b) => b.rssi - a.rssi).map(n => ({ssid: n.ssid, rssi: n.rssi, open: n.open, saved: saved.has(n.ssid), seen: true}));
  for (const s of S.saved) if (!seen.has(s)) rows.push({ssid: s, rssi: null, open: false, saved: true, seen: false});
  rows.forEach(r => r.cur = w.state === 'connected' && w.ssid === r.ssid);
  return rows;
}
function renderWifi() {
  const rows = wifiRows();
  $('#wf-scan').textContent = S.scanning ? 'Đang quét…' : 'Quét lại';
  setHtml($('#wf-list'), rows.length ? rows.map((x, i) => `<li><button class="net" type="button" role="radio" aria-checked="${S.wfSel === x.ssid}" data-i="${i}">
   ${x.rssi === null ? '<span class="sig" aria-hidden="true"></span>' : sig(bars(x.rssi))}<span class="grow"><b class="brk">${esc(x.ssid)}</b><span class="sub">${x.cur ? '<span style="color:var(--moss-t);font-weight:700">Đang nối</span>, ' : ''}${x.saved ? 'đã lưu, ' : ''}${x.seen ? (x.open ? 'mở, không mật khẩu' : 'có mật khẩu') : 'chưa thấy khi quét'}</span></span>
   ${x.rssi === null ? '' : `<span class="small muted mono">${neg(x.rssi)} dBm</span>`}</button></li>`).join('')
    : `<li class="small muted" style="padding:9px 12px">${S.scan ? 'Không thấy mạng nào.' : 'Chưa quét. Bấm Quét lại để tìm mạng quanh dock.'}</li>`);
  const x = rows.find(r => r.ssid === S.wfSel);
  $('#wf-form').hidden = !x;
  if (x) {
    $('#wf-lab').textContent = x.open ? `Nối vào ${x.ssid} (mạng mở)` : `Mật khẩu của ${x.ssid}`;
    $('#wf-pw').hidden = x.open; $('#wf-go').textContent = x.open ? 'Nối' : 'Lưu và nối';
    $('#wf-forget').hidden = !x.saved;
  }
}
async function wifiConnect() {
  const x = wifiRows().find(r => r.ssid === S.wfSel), inp = $('#wf-pw'); if (!x) return;
  const pass = x.open ? '' : inp.value;
  if (!x.open && (pass.length < 8 || pass.length > 63)) {say('wf-msg', 'Mật khẩu phải từ 8 đến 63 ký tự.', true); return}
  inp.value = '';  // xóa ngay khi bấm: mật khẩu chỉ còn trong biến cục bộ `pass` cho tới khi gửi xong
  const r = await api('POST', '/api/wifi/add', {ssid: x.ssid, pass});
  if (r.ok) {logLine('INFO', `Gửi mạng Wi-Fi ${x.ssid} cho dock`); say('wf-msg', `Đã gửi ${x.ssid} cho dock, đang nối…`); await loadSaved(); await pollStatus()}
  else say('wf-msg', r.d.err === 'pass' ? 'Dock từ chối mật khẩu này.' : r.d.err === 'ssid' ? 'Tên mạng không hợp lệ.' : errText(r), true);
}
async function wifiForget() {
  const r = await api('POST', '/api/wifi/forget', {ssid: S.wfSel});
  if (r.ok) {logLine('INFO', `Dock quên mạng ${S.wfSel}`); say('wf-msg', `Dock đã quên ${S.wfSel}.`); S.wfSel = null; await loadSaved(); await pollStatus()}
  else say('wf-msg', errText(r), true);
}
async function loadSaved() {
  const r = await api('GET', '/api/wifi/list');
  if (r.ok && Array.isArray(r.d.nets)) {S.saved = r.d.nets.filter(x => typeof x === 'string'); renderWifi()}
}
async function wifiScan() {
  S.scanning = true; renderWifi();
  const r = await api('POST', '/api/wifi/scan');
  if (!r.ok) {S.scanning = false; renderWifi(); say('wf-msg', errText(r), true); return}
  setTimeout(() => {if (S.scanning) {S.scanning = false; renderWifi()}}, 15000);
}

// ---------- 6. cài đặt: hiển thị ----------
function renderDisplay() {
  const c = cfgOf(), act = document.activeElement;
  const lv = Math.max(1, LEVELS.findIndex(v => v >= c.brightness) + 1 || 5);
  if (act !== $('#hz-b')) {$('#hz-b').value = lv; $('#hz-b-lab').textContent = `Độ sáng, ${lv} trên 5`}
  setHtml($('#hz-theme'), THEMES.map((t, i) => `<button type="button" aria-pressed="${c.theme === i}" data-i="${i}" data-needs-link ${S.link ? '' : 'disabled'}><i style="background:${t.bg};--a:${t.a};--b:${t.b}"></i>${t.n}</button>`).join(''));
  if (act !== $('#hz-idle') && c.idleSec !== undefined) $('#hz-idle').value = String(c.idleSec);
  if (act !== $('#hz-clk') && c.clock !== undefined) $('#hz-clk').value = String(c.clock);
  if (act !== $('#hz-off') && num(c.tempOffset)) $('#hz-off').value = String(Math.round(c.tempOffset * 2) / 2);
  if (act !== $('#hz-snd')) $('#hz-snd').checked = !!c.sound;
}
async function setDock(patch, msgId = 'hz-msg') {
  const r = await api('POST', '/api/dock/set', patch);
  if (r.ok) {say(msgId, ''); await pollStatus()} else {say(msgId, errText(r), true); await pollStatus()}
}

// ---------- ảnh nền ----------
// L = độ chói của vùng tối nhất dưới kính (sau brightness 1.22), hl/hh = độ chói thấp/cao nhất ở góc tiêu đề. Số của ảnh có sẵn đo trước bằng PIL.
const BGS = [
  {id: 'forest-mist', n: 'Rừng sương', src: '/static/bg/forest-mist.jpg', pos: '50% 100%', L: .0032, hl: .950, hh: .963},
  {id: 'mist-lake', n: 'Núi và hồ', src: '/static/bg/mist-lake.jpg', pos: '50% 60%', L: .0358, hl: .236, hh: .982},
  {id: 'mist-slope', n: 'Sườn núi', src: '/static/bg/mist-slope.jpg', pos: '50% 70%', L: .0075, hl: .772, hh: .939}];
const CREAM = [247, 243, 230], NEED = .42, A_MAX = 96;
const lumC = c => {const f = v => {v /= 255; return v <= .03928 ? v / 12.92 : Math.pow((v + .055) / 1.055, 2.4)}; return .2126 * f(c[0]) + .7152 * f(c[1]) + .0722 * f(c[2])};
const hexRGB = h => [1, 3, 5].map(i => parseInt(h.slice(i, i + 2), 16));
function minAlpha(L) {
  const g = 255 * (L <= .00304 ? L * 12.92 : 1.055 * Math.pow(L, 1 / 2.4) - .055);
  for (let a = .5; a < A_MAX / 100; a += .01) if (lumC(CREAM.map(v => a * v + (1 - a) * g)) >= NEED) return Math.ceil(a * 100);
  return A_MAX;
}
const BG = {mode: 'theme', preset: 'forest-mist', color: '#d9d3bd', a: 69, image: false, custom: null};
function bgInfo() {
  if (BG.mode === 'theme') return BGS.find(b => b.id === BG.preset) || BGS[0];
  if (BG.mode === 'image' && BG.custom) return BG.custom;
  if (BG.mode === 'color') {const L = lumC(hexRGB(BG.color)); return {L, hl: L, hh: L}}
  return BGS[0];
}
function bgApply() {
  const b = bgInfo(), box = $('#bg'), img = $('#bg-img'), min = minAlpha(b.L), a = Math.max(BG.a, min);
  box.classList.toggle('plain', BG.mode === 'color'); box.style.background = BG.mode === 'color' ? BG.color : '';
  if (BG.mode === 'theme') {img.src = b.src; img.style.objectPosition = b.pos}
  else if (BG.mode === 'image' && BG.custom) {img.src = BG.custom.url; img.style.objectPosition = '50% 70%'}
  document.documentElement.style.setProperty('--ga', a / 100);
  const s = $('#bg-a'); s.min = min; s.value = a; $('#bg-a-lab').textContent = 'Độ mờ kính, ' + a + '%';
  $('#bg-a-note').textContent = `Thấp nhất ${min}% với nền này, để chữ trên kính còn đọc rõ.`;
  // tiêu đề nằm thẳng trên nền: chọn chữ tối hoặc sáng, không đạt thì đặt lên một tấm kính nhỏ
  const dark = (b.hl + .05) / (.017 + .05), light = (.93) / (b.hh + .05);
  document.documentElement.style.setProperty('--hink', light > dark ? '#F6F1E3' : '#1b2618');
  $$('.page h1').forEach(e => e.classList.toggle('chip', Math.max(dark, light) < 4.5));
  const list = BGS.map(x => ({n: x.n, k: 'theme', id: x.id, css: `url(${x.src}) ${x.pos}/cover`, on: BG.mode === 'theme' && BG.preset === x.id}));
  if (BG.image && BG.custom) list.push({n: 'Ảnh của bạn', k: 'image', id: '', css: `url(${BG.custom.url}) 50% 70%/cover`, on: BG.mode === 'image'});
  list.push({n: 'Màu trơn', k: 'color', id: '', css: BG.color, on: BG.mode === 'color'});
  setHtml($('#bg-list'), list.map(x => `<button type="button" role="radio" aria-checked="${x.on}" aria-pressed="${x.on}" data-k="${x.k}" data-id="${x.id}"><i style="background:${x.css}"></i>${esc(x.n)}</button>`).join(''));
  $('#bg-color').value = BG.color;
}
function analyse(url, cb) {
  const im = new Image();
  im.onload = () => {
    try {
      const c = document.createElement('canvas'); c.width = 48; c.height = 32; const g = c.getContext('2d'); g.imageSmoothingQuality = 'high';
      const t = document.createElement('canvas'); t.width = 192; t.height = 128; t.getContext('2d').drawImage(im, 0, 0, 192, 128); g.drawImage(t, 0, 0, 48, 32);
      const d = g.getImageData(0, 0, 48, 32).data; let L = 1;
      for (let i = 0; i < d.length; i += 4) L = Math.min(L, lumC([d[i], d[i + 1], d[i + 2]].map(v => Math.min(255, v * 1.22))));
      const h = document.createElement('canvas'); h.width = 12; h.height = 4; const q = h.getContext('2d'); q.imageSmoothingQuality = 'high';
      q.drawImage(t, t.width * .12, t.height * .04, t.width * .33, t.height * .14, 0, 0, 12, 4);
      const e = q.getImageData(0, 0, 12, 4).data; let lo = 1, hi = 0;
      for (let i = 0; i < e.length; i += 4) {const v = lumC([e[i], e[i + 1], e[i + 2]]); lo = Math.min(lo, v); hi = Math.max(hi, v)}
      cb({url, L, hl: lo, hh: hi});
    } catch (err) {cb({url, L: 0, hl: 0, hh: 1})}
  };
  im.onerror = () => cb(null); im.src = url;
}
function bgMsg(t) {const m = $('#bg-msg'); m.textContent = t; m.hidden = !t}
let bgSaveTimer = null;
function bgSave(patch) {
  clearTimeout(bgSaveTimer);
  bgSaveTimer = setTimeout(async () => {
    const r = await api('POST', '/api/bg', patch);
    if (!r.ok) bgMsg('Không lưu được lựa chọn nền.');
  }, 150);
}
function loadCustom(then) {
  analyse('/api/bg/image?v=' + Date.now(), r => {
    if (r) BG.custom = r; else {BG.image = false; if (BG.mode === 'image') BG.mode = 'theme'}
    then && then();
  });
}
async function loadBg() {
  const r = await api('GET', '/api/bg');
  if (!r.ok) return;
  Object.assign(BG, {mode: r.d.mode, preset: r.d.preset, color: r.d.color, a: r.d.alpha, image: r.d.image});
  if (BG.image) loadCustom(bgApply); else bgApply();
}
async function bgUpload(f) {
  if (!f) return;
  if (!['image/jpeg', 'image/png', 'image/webp'].includes(f.type)) {bgMsg('Chọn file JPEG, PNG hoặc WebP.'); return}
  if (f.size > 8 * 1024 * 1024) {bgMsg('Ảnh lớn hơn 8 MB, chọn ảnh nhỏ hơn.'); return}
  let resp;
  try {resp = await fetch('/api/bg/upload', {method: 'POST', body: f})} catch (e) {bgMsg('Không gửi được ảnh.'); return}
  if (!resp.ok) {bgMsg(resp.status === 400 ? 'File này không phải ảnh JPEG, PNG hay WebP.' : resp.status === 413 ? 'Ảnh lớn hơn 8 MB.' : 'Không lưu được ảnh.'); return}
  bgMsg(''); BG.image = true; BG.mode = 'image';
  loadCustom(bgApply);
}

// ---------- 4. màn chờ ----------
const MC = {items: [], total: 0, used: 0, listErr: '', src: null, crop: {x: 0, y: 0, z: 1}, name: '', sending: false, pct: 0,
  thumbs: {}, pend: null, posting: false, ctl: null, prevUrl: null, seq: 0, timer: null, del: null};
const MC_MAX = 20 * 1024 * 1024, ASPECT = 160 / 128;
const fmtSize = n => n >= 1048576 ? dec(n / 1048576, 1) + ' MB' : Math.max(1, Math.round(n / 1024)) + ' KB';
const mcErr = r => r.d.msg || errText(r);
function cropWH() {const s = MC.src, w0 = s.w / s.h >= ASPECT ? s.h * ASPECT : s.w; return [w0 / MC.crop.z, w0 / MC.crop.z / ASPECT]}
function getCrop() {const [w, h] = cropWH(); return [Math.round(MC.crop.x), Math.round(MC.crop.y), Math.round(w), Math.round(h)]}
function cropClamp() {
  const [w, h] = cropWH(), c = MC.crop;
  c.x = Math.max(0, Math.min(MC.src.w - w, c.x)); c.y = Math.max(0, Math.min(MC.src.h - h, c.y));
}
function cropLayout() {
  if (!MC.src) return;
  const img = $('#mc-src'), k = img.clientWidth / MC.src.w, [w, h] = cropWH(), win = $('#mc-win');
  if (!k) return;
  win.style.left = MC.crop.x * k + 'px'; win.style.top = MC.crop.y * k + 'px';
  win.style.width = w * k + 'px'; win.style.height = h * k + 'px';
}
function cropChanged() {cropClamp(); cropLayout(); clearTimeout(MC.timer); MC.timer = setTimeout(mcPreview, 120)}
async function mcPreview() {
  const my = ++MC.seq, s = MC.src; if (!s) return;
  if (MC.ctl) MC.ctl.abort();  // yêu cầu cũ chưa xong thì hủy: máy chỉ làm cái mới nhất
  const ctl = MC.ctl = new AbortController();
  let resp;
  try {resp = await fetch('/api/idle/preview', {method: 'POST', signal: ctl.signal, headers: {'Content-Type': 'application/json'}, body: JSON.stringify({id: s.id, crop: getCrop()})})} catch (e) {return}
  if (my !== MC.seq || resp.status === 409) return;
  if (!resp.ok) {let d = {}; try {d = await resp.json()} catch (e) {} say('mc-msg', d.msg || 'Không xem trước được ảnh.', true); return}
  let url; try {url = URL.createObjectURL(await resp.blob())} catch (e) {return}
  if (my !== MC.seq) {URL.revokeObjectURL(url); return}
  const old = MC.prevUrl;
  if (old && old !== MC.pend && !Object.values(MC.thumbs).includes(old)) URL.revokeObjectURL(old);
  MC.prevUrl = url; renderIdle();
}
async function mcLoad(f) {
  if (!f) return;
  if (f.type && !f.type.startsWith('image/')) {say('mc-msg', 'Chọn file ảnh PNG, JPEG, GIF hoặc WebP.', true); return}
  if (f.size > MC_MAX) {say('mc-msg', 'Ảnh lớn hơn 20 MB, chọn ảnh nhỏ hơn.', true); return}
  say('mc-msg', 'Đang đọc ảnh…');
  const fd = new FormData(); fd.append('file', f, f.name);
  let resp, d = {};
  try {resp = await fetch('/api/idle/src', {method: 'POST', body: fd}); try {d = await resp.json()} catch (e) {}} catch (e) {say('mc-msg', 'Không đọc được ảnh.', true); return}
  if (!resp.ok) {say('mc-msg', d.msg || 'Không đọc được ảnh.', true); return}
  say('mc-msg', '');
  if (MC.src) URL.revokeObjectURL(MC.src.url);
  MC.src = {id: d.id, w: d.w, h: d.h, frames: d.frames, url: URL.createObjectURL(f)};
  MC.name = nfc(f.name.replace(/\.[^.]*$/, '')) || 'Ảnh';
  MC.crop.z = 1; MC.crop.x = 0; MC.crop.y = 0;
  const [w, h] = cropWH();
  MC.crop.x = (d.w - w) / 2; MC.crop.y = (d.h - h) / 2;
  $('#mc-zoom').value = 100;
  $('#mc-src').src = MC.src.url;
  renderIdle(); mcPreview();
}
function mcDockSizes() {
  const m = MC.total ? `Còn ${fmtSize(Math.max(0, MC.total - MC.used))} trên ${fmtSize(MC.total)}` : (MC.listErr || 'Chưa đọc được từ dock.');
  $('#mc-free').textContent = m; $('#mc-bar').style.width = MC.total ? Math.min(100, MC.used / MC.total * 100) + '%' : '0';
}
function renderIdle() {
  const up = !!S.link, busy = MC.sending, L = MC.items, src = MC.src, cl = cfgOf().idleClock;
  $('#mc-crop').hidden = !src; $('#mc-zoom').disabled = !src;
  if (src) {$('#mc-cname').textContent = `${MC.name}, ${src.w}×${src.h}${src.frames > 1 ? ', ' + src.frames + ' khung' : ''}`; cropLayout()}
  $('#mc-zoom-lab').textContent = `Cắt khung: phóng to, ${Math.round(MC.crop.z * 100)}%`;
  const sync = $('#mc-sync'); sync.disabled = !up || !src || busy; sync.textContent = busy ? `Đang gửi… ${MC.pct}%` : 'Gửi lên dock';
  const im = $('#mc-img'); im.hidden = !(src && MC.prevUrl); $('#mc-empty').hidden = !im.hidden;
  if (!im.hidden && im.dataset.u !== MC.prevUrl) {im.dataset.u = MC.prevUrl; MC.luma = null; im.src = MC.prevUrl}
  $$('#mc-pos button').forEach(b => b.setAttribute('aria-pressed', String(+b.dataset.v === (num(cl) && cl >= 0 && cl <= 5 ? cl : 0))));
  const pos = num(cl) && cl >= 0 && cl <= 5 ? cl : 0;
  const c = $('#mc-clk'); c.className = 'clk' + ['', ' c', ' n', ' bl', ' tl', ' tr'][pos] + (MC.luma && MC.luma[pos] >= 140 ? ' lt' : '');
  const isec = cfgOf().idleSec, on = num(isec) && isec > 0, act = document.activeElement;
  if (act !== $('#mc-on')) $('#mc-on').checked = on;
  if (act !== $('#mc-idle') && on) $('#mc-idle').value = String(isec);
  $('#mc-idle').disabled = !up || !on;
  renderIdleClock(); mcDockSizes();
  const thumb = (file, fr) => MC.thumbs[file] ? `<div class="thumb" aria-hidden="true"><img alt="" src="${MC.thumbs[file]}"></div>` : `<div class="thumb ph" aria-hidden="true">${fr > 1 ? 'GIF' : 'Ảnh'}</div>`;
  let h = '';
  if (busy) h += `<li><div class="thumb ${MC.pend ? '' : 'ph'}" aria-hidden="true">${MC.pend ? `<img alt="" src="${MC.pend}">` : 'Ảnh'}</div><div class="grow"><b class="brk" style="display:block;font-weight:700;line-height:1.35">${esc(MC.name)}</b><div class="bar prog" role="progressbar" aria-valuenow="${MC.pct}" aria-valuemin="0" aria-valuemax="100" aria-label="Đang gửi"><i style="width:${MC.pct}%"></i></div><span class="small muted">Đang gửi lên dock, ${MC.pct}%</span></div></li>`;
  h += L.map((x, i) => {
    const off = !up || busy, ask = MC.del === Number(x.file);
    return `<li>${thumb(Number(x.file), Number(x.frames))}<div class="grow"><b class="brk" style="display:block;font-weight:600;line-height:1.35">${esc(x.name || 'Không tên')}</b><span class="small muted">${Number(x.frames) > 1 ? Number(x.frames) + ' khung' : 'Ảnh tĩnh'}, ${esc(fmtSize(Number(x.size)))}</span></div>
     <div class="row" style="gap:10px"><button type="button" class="lnk dim" data-mv="-1" data-i="${i}" aria-label="Lên, ${esc(x.name)}" ${off || i === 0 ? 'disabled' : ''}>Lên</button><button type="button" class="lnk dim" data-mv="1" data-i="${i}" aria-label="Xuống, ${esc(x.name)}" ${off || i === L.length - 1 ? 'disabled' : ''}>Xuống</button>
     ${ask ? `<button type="button" class="lnk bad" data-delok="${Number(x.file)}" aria-label="Xóa thật ${esc(x.name)}" ${off ? 'disabled' : ''}>Xóa thật?</button><button type="button" class="lnk dim" data-delno="1">Hủy</button>` : `<button type="button" class="lnk bad" data-del="${Number(x.file)}" aria-label="Xóa ${esc(x.name)}" ${off ? 'disabled' : ''}>Xóa</button>`}</div></li>`;
  }).join('');
  if (!h) h = `<li class="empty-row">${up ? (MC.listErr || 'Chưa có ảnh nào. Dock đang hiện đồng hồ lá rơi.') : 'Chưa nối dock.'}</li>`;
  setHtml($('#mc-list'), h);
}
function renderIdleClock() {
  const ep = dockEpoch(), t = ep !== null ? fmtClock(ep, cfgOf().clock) : '09:41';
  if ($('#mc-clk').textContent !== t) $('#mc-clk').textContent = t;
}
async function loadIdle() {
  if (!S.link) return;
  const r = await api('GET', '/api/idle/list');
  if (r.status === 409 && r.d.err === 'busy') {MC.sending = true; renderIdle(); return}
  if (r.ok && MC.sending && !MC.posting) {MC.sending = false; MC.pend = null}  // dock không còn bận: lỡ img_done thì không kẹt "Đang gửi"
  if (r.ok) {MC.items = r.d.items || []; MC.total = r.d.total || 0; MC.used = r.d.used || 0; MC.listErr = ''}
  else {MC.items = []; MC.total = 0; MC.listErr = mcErr(r)}
  renderIdle();
}
async function mcSend() {
  if (!MC.src || MC.sending) return;
  // đặt trạng thái "đang gửi" trước khi gọi: ảnh nhỏ có thể gửi xong (img_done) trước khi phản hồi HTTP về tới
  MC.sending = true; MC.posting = true; MC.pct = 0; MC.pend = MC.prevUrl; say('mc-msg', ''); renderIdle();
  const r = await api('POST', '/api/idle/send', {id: MC.src.id, crop: getCrop(), name: MC.name});
  MC.posting = false;
  if (!r.ok) {MC.sending = r.status === 409; MC.pend = null; say('mc-msg', mcErr(r), true); renderIdle()}
}
async function mcMove(i, d) {
  const ids = MC.items.map(x => x.file), j = i + d; if (j < 0 || j >= ids.length) return;
  [ids[i], ids[j]] = [ids[j], ids[i]];
  const r = await api('POST', '/api/idle/order', {files: ids});
  if (!r.ok) say('mc-msg', mcErr(r), true); else say('mc-msg', '');
  await loadIdle();
}
async function mcDelete(file) {
  MC.del = null;
  const r = await api('DELETE', '/api/idle/' + file);
  if (r.ok) {logLine('INFO', 'Xóa một ảnh màn chờ'); say('mc-msg', '')} else say('mc-msg', mcErr(r), true);
  await loadIdle();
}
function idleEvent(m) {
  if (m.evt === 'img_progress') {MC.sending = true; MC.pct = m.pct; renderIdle()}
  else if (m.evt === 'img_done') {
    MC.sending = false; if (MC.pend) MC.thumbs[m.file] = MC.pend; MC.pend = null;
    logLine('INFO', 'Đã gửi một ảnh màn chờ lên dock'); say('mc-msg', 'Đã gửi ảnh lên dock.'); loadIdle();
  } else if (m.evt === 'img_error') {
    MC.sending = false; MC.pend = null; logLine('WARN', 'Gửi ảnh màn chờ không xong');
    say('mc-msg', m.msg || 'Không gửi được ảnh.', true); renderIdle(); loadIdle();
  }
}

// ---------- vẽ lại ----------
function renderAll() {renderOverview(); renderWeather(); renderDisplay(); renderWifi(); renderIdle()}

// ---------- WebSocket ----------
let ws = null, wsTimer = null, hadWs = false;
function connectWs() {
  clearTimeout(wsTimer);
  ws = new WebSocket(`ws://${location.host}/ws`);
  ws.onmessage = ev => {
    let m; try {m = JSON.parse(ev.data)} catch (e) {return}
    onEvent(m);
  };
  ws.onopen = () => {if (hadWs) {logLine('INFO', 'Nối lại với app'); loadIdle()} hadWs = true};
  ws.onclose = () => {setLink(false); wsTimer = setTimeout(connectWs, 2000)};
  ws.onerror = () => {};
}
function onEvent(m) {
  switch (m.evt) {
    case 'link':
      if (m.up) {logLine('INFO', 'Dock nối USB'); setLink(true); pollStatus(); loadSaved()}
      else {logLine('WARN', 'Mất kết nối dock'); setLink(false)}
      break;
    case 'img_progress': case 'img_done': case 'img_error': idleEvent(m); break;
    case 'hello': if (typeof m.fw === 'string') {S.fw = m.fw; renderOverview()} break;
    case 'dock_reboot': logLine('WARN', 'Dock khởi động lại, đồng bộ lại'); pollStatus(); break;
    case 'app_seen': logLine('INFO', `App mới xuất hiện: ${m.name} (đang tắt)`); loadApps(); break;
    case 'wifi': logLine('INFO', `Wi-Fi của dock: ${WSTATE[m.state] || m.state}`); pollStatus(); break;
    case 'scan':
      S.scan = (m.nets || []).filter(n => n && typeof n.ssid === 'string' && n.ssid); S.scanning = false;
      logLine('INFO', `Quét Wi-Fi xong, thấy ${S.scan.length} mạng`); renderWifi(); break;
  }
}

// ---------- gắn sự kiện ----------
$('#tb-add').onclick = async () => {
  const o = $('#tb-addp').hidden; $('#tb-addp').hidden = !o; $('#tb-add').setAttribute('aria-expanded', o);
  $('#tb-add').textContent = o ? 'Đóng' : 'Thêm app…'; $('#tb-msg').classList.remove('on');
  if (o) {
    $('#tb-q').focus();
    if (!S.installed) {
      const r = await api('GET', '/api/apps/installed'); S.installed = r.ok ? (r.d.apps || []) : []; renderInst();
    }
  }
};
$('#tb-q').addEventListener('input', renderInst);
$('#tb-inst').addEventListener('click', e => {const b = e.target.closest('button[data-add]'); if (b) addApp(b.dataset.add)});
$('#tb-name-go').onclick = async () => {if (await addApp($('#tb-name').value)) $('#tb-name').value = ''};
$('#tb-name').addEventListener('keydown', e => {if (e.key === 'Enter') {e.preventDefault(); $('#tb-name-go').click()}});
$('#tb-apps').addEventListener('change', e => {if (e.target.matches('input')) putApp(S.apps[+e.target.dataset.i], {enabled: e.target.checked})});
$('#tb-apps').addEventListener('click', async e => {
  const b = e.target.closest('.tog button');
  if (b) {putApp(S.apps[+b.parentNode.dataset.i], {sound: b.dataset.s === '1'}); return}
  const r = e.target.closest('button[data-rm]');
  if (r) {
    const x = S.apps[+r.dataset.rm], res = await api('DELETE', '/api/apps/' + encodeURIComponent(x.name));
    if (res.ok) logLine('INFO', `Bỏ app ${x.name}`);
    loadApps();
  }
});
$('#t-send').onclick = async () => {
  const r = await api('POST', '/api/notify/test');
  say('t-ok', r.ok ? 'Đã gửi thử. Dock nhận được thì hiện thông báo trên màn hình.' : errText(r), !r.ok);
  if (r.ok) logLine('INFO', 'Gửi thông báo thử lên dock');
};
$('#w-q').addEventListener('input', e => {clearTimeout(geoTimer); geoTimer = setTimeout(() => geoSearch(e.target.value), 350)});
$('#w-q').addEventListener('keydown', e => {if (e.key === 'Enter') {e.preventDefault(); clearTimeout(geoTimer); geoSearch(e.target.value)}});
$('#w-res').addEventListener('click', e => {const b = e.target.closest('button'); if (b && !b.disabled) pickPlace(+b.dataset.i)});
$('#wf-scan').onclick = wifiScan;
$('#wf-list').addEventListener('click', e => {
  const b = e.target.closest('button[data-i]'); if (!b) return;
  const x = wifiRows()[+b.dataset.i]; S.wfSel = x.ssid; $('#wf-pw').value = ''; say('wf-msg', ''); renderWifi();
});
$('#wf-go').onclick = wifiConnect;
$('#wf-pw').addEventListener('keydown', e => {if (e.key === 'Enter') {e.preventDefault(); wifiConnect()}});
$('#wf-forget').onclick = wifiForget;
$('#hz-b').oninput = e => {$('#hz-b-lab').textContent = `Độ sáng, ${e.target.value} trên 5`};
$('#hz-b').onchange = e => setDock({brightness: LEVELS[+e.target.value - 1]});
$('#hz-theme').addEventListener('click', e => {const b = e.target.closest('button'); if (b && !b.disabled) setDock({theme: +b.dataset.i})});
$('#hz-idle').onchange = e => setDock({idleSec: +e.target.value});
$('#hz-clk').onchange = e => setDock({clock: +e.target.value});
$('#hz-off').innerHTML = Array.from({length: 9}, (_, i) => (i - 4) / 2).map(v => `<option value="${v}">${v > 0 ? '+' : v < 0 ? '−' : ''}${dec(Math.abs(v))} độ</option>`).join('');
$('#hz-off').onchange = e => setDock({tempOffset: +e.target.value});
$('#mc-drop').onclick = () => $('#mc-file').click();
$('#mc-drop').addEventListener('keydown', e => {if (e.key === 'Enter' || e.key === ' ') {e.preventDefault(); $('#mc-file').click()}});
$('#mc-file').onchange = e => {const inp = e.target, f = inp.files[0]; inp.value = ''; mcLoad(f)};
['dragenter', 'dragover'].forEach(t => $('#mc-drop').addEventListener(t, e => {e.preventDefault(); $('#mc-drop').classList.add('over')}));
['dragleave', 'drop'].forEach(t => $('#mc-drop').addEventListener(t, e => {e.preventDefault(); $('#mc-drop').classList.remove('over'); if (t === 'drop') mcLoad(e.dataTransfer.files[0])}));
['dragover', 'drop'].forEach(t => addEventListener(t, e => e.preventDefault()));  // thả trượt ra ngoài ô thì không mở file thay trang
$('#mc-src').addEventListener('load', cropLayout);
addEventListener('resize', cropLayout);
$('#mc-zoom').oninput = e => {
  if (!MC.src) return;
  const [w, h] = cropWH(), cx = MC.crop.x + w / 2, cy = MC.crop.y + h / 2;
  MC.crop.z = +e.target.value / 100; const [w2, h2] = cropWH(); MC.crop.x = cx - w2 / 2; MC.crop.y = cy - h2 / 2;
  $('#mc-zoom-lab').textContent = `Cắt khung: phóng to, ${Math.round(MC.crop.z * 100)}%`; cropChanged();
};
(() => {
  const win = $('#mc-win'); let drag = null;
  win.addEventListener('pointerdown', e => {
    if (!MC.src) return;
    drag = {sx: e.clientX, sy: e.clientY, x: MC.crop.x, y: MC.crop.y, k: $('#mc-src').clientWidth / MC.src.w};
    win.setPointerCapture(e.pointerId); win.focus(); e.preventDefault();
  });
  win.addEventListener('pointermove', e => {
    if (!drag) return;
    MC.crop.x = drag.x + (e.clientX - drag.sx) / drag.k; MC.crop.y = drag.y + (e.clientY - drag.sy) / drag.k; cropChanged();
  });
  const end = () => {drag = null};
  win.addEventListener('pointerup', end); win.addEventListener('pointercancel', end);
  win.addEventListener('keydown', e => {
    const step = {ArrowLeft: [-1, 0], ArrowRight: [1, 0], ArrowUp: [0, -1], ArrowDown: [0, 1]}[e.key];
    if (!step || !MC.src) return;
    const [w, h] = cropWH(); e.preventDefault();
    MC.crop.x += step[0] * w * .05; MC.crop.y += step[1] * h * .05; cropChanged();
  });
})();
$('#mc-sync').onclick = mcSend;
$('#mc-pos').addEventListener('click', e => {const b = e.target.closest('button'); if (b && !b.disabled) setDock({idleClock: +b.dataset.v}, 'mc-msg')});
$('#mc-list').addEventListener('click', e => {
  const b = e.target.closest('button'); if (!b || b.disabled) return;
  if (b.dataset.mv) mcMove(+b.dataset.i, +b.dataset.mv);
  else if (b.dataset.del) {MC.del = +b.dataset.del; renderIdle()}
  else if (b.dataset.delok) mcDelete(+b.dataset.delok);
  else if (b.dataset.delno) {MC.del = null; renderIdle()}
});
$('#hz-snd').onchange = e => setDock({sound: e.target.checked});
async function loadAutostart() {
  const r = await api('GET', '/api/autostart');
  if (r.ok) $('#as-on').checked = !!r.d.on;
}
$('#as-on').onchange = async e => {
  const want = e.target.checked, r = await api('POST', '/api/autostart', {on: want});
  if (r.ok) {e.target.checked = !!r.d.on; say('as-msg', r.d.on ? 'Đã bật tự chạy khi bật máy.' : 'Đã tắt tự chạy khi bật máy.')}
  else {e.target.checked = !want; say('as-msg', 'Không ghi được cài đặt tự chạy.', true)}
};
loadAutostart();
$('#bg-list').addEventListener('click', e => {
  const b = e.target.closest('button'); if (!b) return;
  BG.mode = b.dataset.k; const patch = {mode: BG.mode};
  if (BG.mode === 'theme') {BG.preset = b.dataset.id; patch.preset = BG.preset}
  bgApply(); bgSave(patch);
});
$('#bg-a').oninput = e => {BG.a = +e.target.value; bgApply(); bgSave({alpha: BG.a})};
$('#bg-color').oninput = e => {BG.color = e.target.value; BG.mode = 'color'; bgApply(); bgSave({mode: 'color', color: BG.color})};
$('#bg-pick').onclick = () => $('#bg-file').click();
$('#bg-file').onchange = e => {const inp = e.target, f = inp.files[0]; inp.value = ''; bgUpload(f)};
$('#lg-copy').onclick = async () => {
  try {await navigator.clipboard.writeText($('#lg').textContent); $('#lg-msg').textContent = 'Đã sao chép.'} catch (e) {$('#lg-msg').textContent = 'Không sao chép được.'}
};
window.RetroBg = {set(o) {Object.assign(BG, o); bgApply()}, state: BG, min: () => minAlpha(bgInfo().L)};

// ---------- khởi động ----------
$$('[data-needs-link]').forEach(e => {e.disabled = true});
document.body.classList.add('nolink');
renderLog(); renderApps(); $('#w-msg').textContent = 'Gõ tên thành phố hoặc huyện để tìm.';
show(); renderAll(); bgApply();
loadBg(); loadApps(); connectWs(); pollStatus();
setInterval(pollStatus, 3000);
setInterval(() => {if (S.st) {renderPreview(); const ep = dockEpoch(); if (ep !== null && $('#p-tong-quan').classList.contains('on')) renderOverview(); if (ep !== null && $('#p-man-cho').classList.contains('on')) renderIdleClock()}}, 1000);

// Màu giờ trên ảnh xem trước: cùng quy tắc với dock (độ sáng trung bình vùng dưới giờ >= 140 thì chữ đen).
// Vùng tính trên khung 160x128, theo vị trí 0..5 (dưới phải, giữa, ẩn, dưới trái, trên trái, trên phải).
const MC_BOX = [[112, 104, 42, 20], [35, 44, 90, 36], null, [6, 104, 42, 20], [6, 6, 42, 20], [112, 6, 42, 20]];
$('#mc-img').addEventListener('load', e => {
  try {
    const cv = document.createElement('canvas'); cv.width = 160; cv.height = 128;
    const cx = cv.getContext('2d', {willReadFrequently: true}); cx.drawImage(e.target, 0, 0, 160, 128);
    MC.luma = MC_BOX.map(b => {
      if (!b) return 0;
      const d = cx.getImageData(b[0], b[1], b[2], b[3]).data; let t = 0;
      for (let i = 0; i < d.length; i += 4) t += (d[i] * 77 + d[i + 1] * 150 + d[i + 2] * 29) >> 8;
      return t / (d.length / 4);
    });
  } catch (_) {MC.luma = null}
  renderIdle();
});
$('#mc-on').onchange = e => setDock({idleSec: e.target.checked ? (+$('#mc-idle').value || 60) : 0}, 'mc-msg');
$('#mc-idle').onchange = e => setDock({idleSec: +e.target.value}, 'mc-msg');
