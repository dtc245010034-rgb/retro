#include "uiact.h"
#include "text.h"

bool applyUiAct(Model& m, WifiMgr& w, uint32_t now) {
  const UiAct a = m.act;
  m.act = UiAct();
  if (a.kind == UiAct::SetWifi) {
    w.setEnabled(m.cfg.wifi, now);
    return true;
  }
  if (a.kind != UiAct::Connect && a.kind != UiAct::Forget) return false;
  std::string raw;
  bool found = false;
  for (const WifiNet& n : w.nets()) {
    if (cleanText(n.ssid, 32) == a.ssid) { raw = n.ssid; found = true; break; }
  }
  if (!found) return false;
  if (a.kind == UiAct::Connect) w.connectTo(raw, now);
  else w.forget(raw);
  return false;
}

void syncNets(Model& m, const WifiMgr& w) {
  std::vector<std::string> v;
  for (const WifiNet& n : w.nets()) v.push_back(cleanText(n.ssid, 32));
  if (v != m.env.nets) m.env.nets = v;
}
