#include "devices.h"
#include <algorithm>
#include <cstring>

static uint32_t crc32(const uint8_t* d, size_t n) {
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < n; ++i) {
    c ^= d[i];
    for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
  }
  return ~c;
}

int DevStore::find(const uint8_t mac[6]) const {
  for (size_t i = 0; i < v_.size(); ++i) if (std::memcmp(v_[i].mac, mac, 6) == 0) return (int)i;
  return -1;
}

uint8_t DevStore::nextNum() const {
  for (uint8_t n = 1; n < 255; ++n) {
    bool used = false;
    for (const DevRec& d : v_) if (d.num == n) { used = true; break; }
    if (!used) return n;
  }
  return 255;
}

uint8_t DevStore::numFor(const uint8_t mac[6]) const {
  const int i = find(mac);
  return i >= 0 ? v_[i].num : nextNum();
}

bool DevStore::seen(int i, uint32_t now) {
  if (i < 0 || i >= (int)v_.size()) return false;
  const bool was = v_[i].ok;
  v_[i].ok = true;
  v_[i].lastSeen = now;
  return !was;
}

bool DevStore::tickOffline(uint32_t now) {
  bool changed = false;
  for (DevRec& d : v_) {
    if (d.ok && (uint32_t)(now - d.lastSeen) >= kOfflineMs) { d.ok = false; changed = true; }
  }
  return changed;
}

bool forgetDevice(DevStore& s, CmdQueue& q, int i) {
  if (!s.forget(i)) return false;
  q.onForget(i);
  return true;
}

int DevStore::add(const uint8_t mac[6], const uint8_t lmk[16], uint32_t now) {
  const int i = find(mac);
  if (i >= 0) {
    std::memcpy(v_[i].lmk, lmk, 16);
    v_[i].ok = true;
    v_[i].lastSeen = now;
    return i;
  }
  if (v_.size() >= kMaxDevs) return -1;
  DevRec r;
  std::memcpy(r.mac, mac, 6);
  std::memcpy(r.lmk, lmk, 16);
  r.num = nextNum();
  r.ok = true;
  r.lastSeen = now;
  v_.push_back(r);
  return (int)v_.size() - 1;
}

bool DevStore::forget(int i) {
  if (i < 0 || i >= (int)v_.size()) return false;
  v_.erase(v_.begin() + i);
  return true;
}

static constexpr uint8_t kBlobVer = 1;
static constexpr size_t kRecLen = 6 + 16 + 1 + 1 + 1;

std::string DevStore::blob() const {
  std::string b;
  b.push_back((char)kBlobVer);
  b.push_back((char)v_.size());
  for (const DevRec& d : v_) {
    b.append((const char*)d.mac, 6);
    b.append((const char*)d.lmk, 16);
    b.push_back((char)d.num);
    b.push_back((char)(d.on ? 1 : 0));
    b.push_back((char)d.color);
  }
  const uint32_t c = crc32((const uint8_t*)b.data(), b.size());
  for (int k = 0; k < 4; ++k) b.push_back((char)((c >> (8 * k)) & 0xFF));
  return b;
}

bool DevStore::load(const std::string& b) {
  v_.clear();
  if (b.empty()) return true;
  if (b.size() < 6) return false;
  const uint8_t* p = (const uint8_t*)b.data();
  const size_t body = b.size() - 4;
  uint32_t want = 0;
  for (int k = 0; k < 4; ++k) want |= (uint32_t)p[body + k] << (8 * k);
  if (crc32(p, body) != want) return false;
  if (p[0] != kBlobVer) return false;
  const size_t n = p[1];
  if (n > kMaxDevs || body != 2 + n * kRecLen) return false;
  std::vector<DevRec> tmp;
  for (size_t i = 0; i < n; ++i) {
    const uint8_t* r = p + 2 + i * kRecLen;
    DevRec d;
    std::memcpy(d.mac, r, 6);
    std::memcpy(d.lmk, r + 6, 16);
    d.num = r[22]; d.on = r[23] != 0; d.color = r[24];
    if (d.num == 0 || d.color >= 7) return false;
    for (const DevRec& o : tmp) if (std::memcmp(o.mac, d.mac, 6) == 0 || o.num == d.num) return false;
    tmp.push_back(d);
  }
  v_ = tmp;
  return true;
}

// ---- CmdQueue ----
uint16_t CmdQueue::send(int dev, bool on, uint8_t color, uint32_t now) {
  q_.erase(std::remove_if(q_.begin(), q_.end(), [&](const E& e) { return e.dev == dev; }), q_.end());
  ++seq_;
  q_.push_back({dev, seq_, on, color, 0, now});
  return seq_;
}

bool CmdQueue::onState(int dev, uint16_t seq, uint32_t) {
  for (size_t i = 0; i < q_.size(); ++i) {
    if (q_[i].dev == dev && q_[i].seq == seq) { q_.erase(q_.begin() + i); return true; }
  }
  return false;
}

bool CmdQueue::due(uint32_t now, Out& out) {
  for (size_t i = 0; i < q_.size();) {
    E& e = q_[i];
    if ((int32_t)(now - e.next) < 0) { ++i; continue; }
    if (e.sent >= 1 + kCmdResends) {  // da gui du va cho het han
      failed_.push_back(e.dev);
      q_.erase(q_.begin() + i);
      continue;
    }
    ++e.sent;
    e.next = now + kCmdWaitMs;
    out.dev = e.dev; out.seq = e.seq; out.on = e.on; out.color = e.color;
    return true;
  }
  return false;
}

bool CmdQueue::failed(int& dev) {
  if (failed_.empty()) return false;
  dev = failed_.front();
  failed_.erase(failed_.begin());
  return true;
}

void CmdQueue::onForget(int dev) {
  q_.erase(std::remove_if(q_.begin(), q_.end(), [&](const E& e) { return e.dev == dev; }), q_.end());
  failed_.erase(std::remove(failed_.begin(), failed_.end(), dev), failed_.end());
  for (E& e : q_) if (e.dev > dev) --e.dev;
  for (int& d : failed_) if (d > dev) --d;
}

bool CmdQueue::pending(int dev) const {
  for (const E& e : q_) if (e.dev == dev) return true;
  return false;
}

// ---- PairWin ----
void PairWin::open(uint32_t now) {
  tick(now);  // cua so da het gio ma tick chua chay: dong truoc khi xet
  if (st_ != Closed) return;
  st_ = Open; openAt_ = now; full_ = false;
}

bool PairWin::onReq(const uint8_t mac[6], const uint8_t pub[32], uint32_t now, bool storeFull) {
  tick(now);
  if (st_ != Open) return false;
  if (storeFull) { full_ = true; return false; }
  std::memcpy(mac_, mac, 6);
  std::memcpy(pub_, pub, 32);
  st_ = Asking;
  return true;
}

void PairWin::accept() { if (st_ == Asking) st_ = Accepted; }
void PairWin::reject() { if (st_ == Open || st_ == Asking) st_ = Closed; }

void PairWin::tick(uint32_t now) {
  if ((st_ == Open || st_ == Asking) && (uint32_t)(now - openAt_) >= kPairWinMs) st_ = Closed;
}

int PairWin::secondsLeft(uint32_t now) const {
  if (st_ != Open && st_ != Asking) return 0;
  const uint32_t el = now - openAt_;
  if (el >= kPairWinMs) return 0;
  return (int)((kPairWinMs - el + 999) / 1000);
}
