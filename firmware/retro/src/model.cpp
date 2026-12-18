#include "model.h"
#include "text.h"

static const int kPageCount = 5;
static const size_t kMaxNotes = 20;

void Model::press(Key k, uint32_t now) {
  lastInput = now;
  if (idle) {  // phim dau chi danh thuc
    idle = false;
    return;
  }
  if (pairNum > 0) {  // dang hoi "Them Den N?": chi OK / giu OK
    if (k == Key::Ok) { act.kind = UiAct::DevPairAccept; act.ssid.clear(); }
    else if (k == Key::Back) { act.kind = UiAct::DevPairReject; act.ssid.clear(); }
    return;
  }
  switch (k) {
    case Key::Up:
    case Key::Down:
      if (inside && page == Page::Settings && sub == 2) {
        // trang BLE chi co mot man: Len/Xuong khong lam gi
      } else if (inside && confirm) {
        confirmSel = confirmSel ? 0 : 1;
      } else if (inside && detail) {  // chi tiet thong bao: cuon 2 dong, het cuon thi sang thong bao ke
        const int n = static_cast<int>(notes.size());
        if (k == Key::Down) {
          if (scroll < scrollMax) scroll = scroll + 2 < scrollMax ? scroll + 2 : scrollMax;
          else if (n > 0) { sel = sel + 1 < n ? sel + 1 : 0; scroll = 0; notes[sel].read = true; }
        } else {
          if (scroll > 0) scroll = scroll > 2 ? scroll - 2 : 0;
          else if (n > 0) { sel = sel > 0 && sel < n ? sel - 1 : n - 1; scroll = 0; notes[sel].read = true; }
        }
      } else if (!inside && pairOpen) {
        // cua so ghep dang mo: Len/Xuong khong doi trang
      } else if (!inside) {
        int d = (k == Key::Down) ? 1 : kPageCount - 1;
        page = static_cast<Page>((static_cast<int>(page) + d) % kPageCount);
        sel = 0;
      } else {
        // Vong lap: len o dau thi xuong cuoi, xuong o cuoi thi ve dau (chi can mot nut).
        const int n = itemCount > 0 ? itemCount : 1;
        int s = sel + (k == Key::Down ? 1 : -1);
        sel = s < 0 ? n - 1 : (s >= n ? 0 : s);
      }
      break;
    case Key::Ok:
      if (!inside) {
        // Chi trang co muc de chon moi vao duoc; Trang chu, Thoi tiet: OK khong lam gi (truoc day ket phim len/xuong).
        if (page == Page::Notify || page == Page::Devices || page == Page::Settings) inside = true;
      } else if (page == Page::Devices && sub == 3 && confirm) {
        if (confirmSel == 1 && devSel >= 0 && devSel < static_cast<int>(env.devs.size())) {
          const Device& d = env.devs[devSel];
          act.kind = UiAct::DevForget; act.dev = d.idx; act.src = d.src; act.ssid.clear();
          sub = 0; sel = devSel;
        }
        confirm = false;
      } else if (page == Page::Devices && sub == 3) {
        if (devSel < 0 || devSel >= static_cast<int>(env.devs.size())) break;
        const Device& d = env.devs[devSel];
        act.dev = d.idx; act.src = d.src; act.ssid.clear();
        if (sel == 0) { act.kind = UiAct::DevToggle; act.arg = d.on ? 0 : 1; }
        else if (sel == 1) { act.kind = UiAct::DevColor; act.arg = (d.color + 1) % 7; }
        else if (sel == 2) { confirm = true; confirmSel = 0; }
      } else if (page == Page::Devices && !pairOpen) {
        if (sel >= 0 && sel < static_cast<int>(env.devs.size())) { sub = 3; devSel = sel; sel = 0; }
        else if (sel == static_cast<int>(env.devs.size())) { act.kind = UiAct::DevPairOpen; act.ssid.clear(); }
      } else if (page == Page::Settings && confirm) {
        // 0 = Noi, 1 = Quen. Chi phat viec khi mang sel-1 van la mang da mo the (app.cpp co the chua kip syncNets).
        if (sel >= 1 && sel - 1 < static_cast<int>(env.nets.size()) && env.nets[sel - 1] == confirmSsid) {
          act.kind = confirmSel == 0 ? UiAct::Connect : UiAct::Forget;
          act.ssid = confirmSsid;
        }
        confirm = false;
      } else if (page == Page::Settings && sub == 0) {
        if (sel == 1) { sub = 1; sel = 0; }
        else if (sel == 2) { sub = 2; sel = 0; act.kind = UiAct::BleOn; act.ssid.clear(); }
      } else if (page == Page::Settings && sub == 2) {
        // OK khong lam gi o trang BLE
      } else if (page == Page::Settings && sub == 1) {
        if (sel == 0) {
          cfg.wifi = !cfg.wifi;
          act.kind = UiAct::SetWifi;
        } else if (sel - 1 < static_cast<int>(env.nets.size())) {
          confirm = true;  // hoi Noi / Quen cho mang nay
          confirmSel = 0;
          confirmSsid = env.nets[sel - 1];
        }
      } else if (page == Page::Notify && !detail && sel >= 0 && sel < static_cast<int>(notes.size())) {
        detail = true;
        scroll = 0;
        notes[sel].read = true;
      }
      break;
    case Key::Back:
      if (inside && confirm) {
        confirm = false;
      } else if (inside && page == Page::Devices && sub == 3) {
        sub = 0;  // ve danh sach, con tro o thiet bi vua mo
        sel = devSel;
      } else if (inside && page == Page::Devices && pairOpen) {
        act.kind = UiAct::DevPairReject; act.ssid.clear();  // bo cho ghep, o lai trang Thiet bi
      } else if (inside && page == Page::Settings && sub == 1) {
        sub = 0;  // giu OK = Back: ve Cai dat (con tro o muc Wi-Fi)
        sel = 1;
      } else if (inside && page == Page::Settings && sub == 2) {
        sub = 0;  // ve Cai dat (con tro o muc Anh tu dien thoai), tat BLE
        sel = 2;
        act.kind = UiAct::BleOff;
        act.ssid.clear();
      } else if (inside) {
        if (detail) { detail = false; scroll = 0; } else inside = false;
      } else {
        page = Page::Home;
        sel = 0;
      }
      break;
  }
}

void Model::checkConfirm() {
  if (sub == 3 && (page != Page::Devices || !inside || devSel < 0 || devSel >= static_cast<int>(env.devs.size()))) {
    sub = 0;  // thiet bi dang xem bi quen/mat: ve danh sach
    confirm = false;
    sel = 0;
    return;
  }
  if (sub == 3) return;  // the Quen o chi tiet thiet bi hop le chung nao con thiet bi
  if (!confirm) return;
  const int n = static_cast<int>(env.nets.size());
  if (sub != 1 || sel < 1 || sel > n || env.nets[sel - 1] != confirmSsid) confirm = false;
}

void Model::addNote(Notification n, uint32_t now) {
  n.app = cleanText(n.app, 32);
  n.sender = cleanText(n.sender, 64);
  n.body = cleanText(n.body, 1024);
  n.read = false;
  notes.push_front(n);
  while (notes.size() > kMaxNotes) notes.pop_back();
  page = Page::Notify;
  inside = false;
  detail = false;
  scroll = 0;
  sel = 0;
  sub = 0;
  confirm = false;
  idle = false;
  lastInput = now;
}

void Model::tick(uint32_t now) {
  // Dang co ket noi BLE la dang dung dock: khong vao man cho.
  const bool bleBusy = env.ble.connected || env.ble.state == BleState::Pairing || env.ble.state == BleState::Connected ||
                       env.ble.state == BleState::Receiving;
  if (bleBusy) lastInput = now;
  else if (cfg.idleSec > 0 && (uint32_t)(now - lastInput) >= (uint32_t)cfg.idleSec * 1000u) idle = true;
  timeSrc.rebase(now);  // moi vong: khoang cach moc luon ngan, noi suy dung ke ca khi millis tran
  if (timeSrc.valid() && (!clockShown || (int32_t)(now - clockAt) >= 0)) {
    clockShown = true;
    clockAt = now + 1000;
    const LocalTime t = toLocal(timeSrc.epochAt(now));
    env.minutes = t.minutes;
    env.epoch = static_cast<uint32_t>(timeSrc.epochAt(now));
    env.date = dateLabel(t);
  }
}

int Model::unread() const {
  int c = 0;
  for (const Notification& n : notes) if (!n.read) ++c;
  return c;
}
