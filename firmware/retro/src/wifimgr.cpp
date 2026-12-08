#include "wifimgr.h"

WifiErr classifyReason(int reason) {
  switch (reason) {
    case 15: case 202: case 204: return WifiErr::BadPass;
    case 201: return WifiErr::NoAp;
    case 0: return WifiErr::None;
    default: return WifiErr::Other;
  }
}

const char* wifiStateName(WifiState s) {
  switch (s) {
    case WifiState::Off: return "off";
    case WifiState::NoSaved: return "nosaved";
    case WifiState::Connecting: return "connecting";
    case WifiState::Connected: return "connected";
    case WifiState::Failed: return "failed";
  }
  return "off";
}

const char* wifiErrName(WifiErr e) {
  switch (e) {
    case WifiErr::None: return "none";
    case WifiErr::BadPass: return "badpass";
    case WifiErr::NoAp: return "noap";
    case WifiErr::Other: return "other";
  }
  return "none";
}

int WifiMgr::indexOf(const std::string& ssid) const {
  for (size_t i = 0; i < nets_.size(); ++i) if (nets_[i].ssid == ssid) return (int)i;
  return -1;
}

bool WifiMgr::add(const std::string& ssid, const std::string& pass) {
  if (ssid.empty() || ssid.size() > 32 || ssid.find('\0') != std::string::npos) return false;
  if (pass.find('\0') != std::string::npos) return false;
  if (!pass.empty() && (pass.size() < 8 || pass.size() > 63)) return false;
  const int i = indexOf(ssid);
  if (i >= 0) {
    nets_[i].pass = pass;
    meta_[i] = Meta();
  } else {
    if (nets_.size() >= kWifiMaxNets) { nets_.erase(nets_.begin()); meta_.erase(meta_.begin()); }
    nets_.push_back(WifiNet{ssid, pass});
    meta_.push_back(Meta());
  }
  ++rev_;
  // dang nghi (hoac chua co mang) thi thu ngay; dang noi / dang thu thi de yen
  if (enabled_ && state_ != WifiState::Connected && state_ != WifiState::Connecting) needRound_ = true;
  return true;
}

bool WifiMgr::forget(const std::string& ssid) {
  const int i = indexOf(ssid);
  if (i < 0) return false;
  const WifiNet* t = target();
  const bool inUse = t && t->ssid == ssid && (state_ == WifiState::Connected || state_ == WifiState::Connecting);
  nets_.erase(nets_.begin() + i);
  meta_.erase(meta_.begin() + i);
  if (lastOk_ == ssid) lastOk_.clear();
  ++rev_;
  if (inUse && enabled_) { pendDisc_ = true; needRound_ = true; retry_ = false; advance_ = false; }
  return true;
}

bool WifiMgr::connectTo(const std::string& ssid, uint32_t) {
  const int i = indexOf(ssid);
  if (i < 0 || !enabled_) return false;
  const WifiNet* t = target();
  if (t && t->ssid == ssid && state_ == WifiState::Connected) return true;  // da noi mang nay
  meta_[i] = Meta();
  lastOk_ = ssid;  // vong moi thu mang nay truoc
  retry_ = advance_ = false;
  needRound_ = true;
  rests_ = 0;
  if (state_ == WifiState::Connected || state_ == WifiState::Connecting) pendDisc_ = true;
  return true;
}

void WifiMgr::setEnabled(bool on, uint32_t) {
  if (on == enabled_) return;
  enabled_ = on;
  retry_ = advance_ = needRound_ = false;
  if (!on) {
    state_ = WifiState::Off;
    pendDisc_ = true;
  } else {
    pendDisc_ = false;
    state_ = WifiState::NoSaved;  // tick() doi lai theo so mang
    needRound_ = true;
  }
}

void WifiMgr::onConnected(uint32_t) {
  if (!enabled_) return;
  state_ = WifiState::Connected;
  err_ = WifiErr::None;
  retry_ = advance_ = false;
  rests_ = 0;
  const WifiNet* t = target();
  if (t) {
    lastOk_ = t->ssid;
    const int i = indexOf(t->ssid);
    if (i >= 0) meta_[i] = Meta();
  }
}

void WifiMgr::onDisconnected(int reason, uint32_t now) {
  // WIFI_REASON_ASSOC_LEAVE (8): thuong do chinh minh ngat de thu mang khac; bo qua tru khi dang Connected
  // (luc do la mat ket noi that, xu ly nhu moi ma khac)
  if (reason == 8 && state_ != WifiState::Connected) return;
  if (!enabled_) return;
  reason_ = reason;
  err_ = classifyReason(reason);
  if (state_ == WifiState::Connected) {  // mat mang: bat dau vong moi ngay, mang vua noi duoc thu truoc
    state_ = WifiState::Connecting;
    needRound_ = true;
    rests_ = 0;
    return;
  }
  if (state_ != WifiState::Connecting || needRound_ || cur_ < 0) return;
  const WifiNet* t = target();
  if (!t) return;
  Meta& m = meta_[indexOf(t->ssid)];
  if (err_ == WifiErr::BadPass) {
    if (++m.strikes >= 2) {  // sai mat khau 2 lan lien tiep: bo mang nay cho toi khi add lai
      m.dropped = true;
      advance_ = true;
      retry_ = false;
      return;
    }
  } else {
    m.strikes = 0;
  }
  retry_ = true;
  retryAt_ = now + kRetryMs;
}

const WifiNet* WifiMgr::target() const {
  if (cur_ < 0 || cur_ >= (int)order_.size()) return nullptr;
  const int i = indexOf(order_[cur_]);
  return i >= 0 ? &nets_[i] : nullptr;
}

bool WifiMgr::allDropped() const {
  for (const Meta& m : meta_) if (!m.dropped) return false;
  return true;
}

// Vong moi: mang noi duoc gan nhat truoc, roi den cac mang con lai theo thu tu luu.
WifiMgr::Act WifiMgr::newRound(uint32_t now) {
  order_.clear();
  cur_ = -1;
  if (indexOf(lastOk_) >= 0) order_.push_back(lastOk_);
  for (const WifiNet& n : nets_) if (n.ssid != lastOk_) order_.push_back(n.ssid);
  return startNext(now);
}

WifiMgr::Act WifiMgr::startNext(uint32_t now) {
  retry_ = advance_ = false;
  while (++cur_ < (int)order_.size()) {
    const int i = indexOf(order_[cur_]);
    if (i < 0 || meta_[i].dropped) continue;
    state_ = WifiState::Connecting;
    attemptAt_ = now;
    return Act::Begin;
  }
  endRound(now);
  return Act::None;
}

void WifiMgr::endRound(uint32_t now) {
  state_ = WifiState::Failed;
  cur_ = -1;
  if (err_ == WifiErr::None) err_ = WifiErr::Other;
  static const uint32_t kRest[] = {30000, 60000, 120000};
  restUntil_ = now + kRest[rests_ < 2 ? rests_ : 2];
  if (rests_ < 1000) ++rests_;
}

WifiMgr::Act WifiMgr::tick(uint32_t now) {
  if (pendDisc_) { pendDisc_ = false; return Act::Disconnect; }
  if (!enabled_) { state_ = WifiState::Off; return Act::None; }
  if (nets_.empty()) { state_ = WifiState::NoSaved; needRound_ = false; cur_ = -1; return Act::None; }
  if (needRound_) { needRound_ = false; rests_ = state_ == WifiState::Failed || state_ == WifiState::NoSaved ? 0 : rests_; return newRound(now); }
  switch (state_) {
    case WifiState::Connected: return Act::None;
    case WifiState::Connecting:
      if ((int32_t)(now - attemptAt_) >= (int32_t)kAttemptMs || advance_) {
        if (!advance_) {  // het 20 s: tinh la loi thuong, khong phai sai mat khau
          const WifiNet* t = target();
          if (t) meta_[indexOf(t->ssid)].strikes = 0;
          if (err_ == WifiErr::None) err_ = WifiErr::Other;
        }
        return startNext(now);
      }
      if (retry_ && (int32_t)(now - retryAt_) >= 0) { retry_ = false; return Act::Begin; }
      return Act::None;
    case WifiState::Failed:
      if (allDropped()) return Act::None;
      if ((int32_t)(now - restUntil_) >= 0) return newRound(now);
      return Act::None;
    case WifiState::NoSaved:
    case WifiState::Off:
      return newRound(now);
  }
  return Act::None;
}
