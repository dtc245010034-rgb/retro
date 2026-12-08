#include "idleplay.h"
#include <cstdlib>

IdlePlayer::IdlePlayer(AllocFn a, FreeFn f) : alloc_(a ? a : std::malloc), free_(f ? f : std::free) {}

bool IdlePlayer::bad(int f) const {
  for (int b : bad_) if (b == f) return true;
  return false;
}

void IdlePlayer::enter(ImgStore& store, uint32_t now) {
  leave();
  store_ = &store;
  bad_.clear();
  if (!store.mounted() || store.items().empty()) return;
  // can le 64 byte cho an toan voi lv_canvas
  raw_ = alloc_(kRvPixels * 2 + 64);
  if (!raw_) return;
  px_ = reinterpret_cast<uint16_t*>((reinterpret_cast<uintptr_t>(raw_) + 63) & ~static_cast<uintptr_t>(63));
  // bat dau tu anh ke sau anh da phat lan truoc
  size_t first = 0;
  const std::vector<ImgItem>& it = store.items();
  for (size_t i = 0; i < it.size(); ++i)
    if (it[i].file == lastFile_) first = (i + 1) % it.size();
  startAt(first, now);
}

void IdlePlayer::leave() {
  active_ = false;
  curFile_ = -1;
  if (store_) store_->closeReader();
  store_ = nullptr;
  if (raw_) free_(raw_);
  raw_ = nullptr;
  px_ = nullptr;
}

bool IdlePlayer::startAt(size_t first, uint32_t now) {
  active_ = false;
  curFile_ = -1;
  if (!store_ || !px_) return false;
  const size_t n = store_->items().size();
  for (size_t k = 0; k < n; ++k) {
    const size_t i = (first + k) % n;
    const int f = store_->items()[i].file;
    if (bad(f)) continue;
    RvSrc* src = nullptr;
    uint16_t d = 0;
    if (store_->openReader(f, src) && rd_.open(*src) && rd_.next(px_, d)) {
      idx_ = i;
      curFile_ = lastFile_ = f;
      frames_ = rd_.frames();
      shown_ = 0;
      start_ = now;
      nextAt_ = now + d;
      active_ = true;
      return true;
    }
    bad_.push_back(f);
  }
  store_->closeReader();
  return false;
}

bool IdlePlayer::tick(uint32_t now) {
  if (!active_) return false;
  const size_t n = store_->items().size();
  if (store_->readerFile() != curFile_) {  // file bi xoa luc dang phat
    return startAt(n ? (idx_ + 1) % n : 0, now);
  }
  const uint32_t el = now - start_;
  const size_t nextIdx = n ? (idx_ + 1) % n : 0;
  if (el >= kIdleMaxMs) return startAt(nextIdx, now);
  if (frames_ <= 1) return el >= kIdleStillMs ? startAt(nextIdx, now) : false;
  if (static_cast<int32_t>(now - nextAt_) < 0) return false;
  if (shown_ == frames_ - 1u && el >= kIdleStillMs) return startAt(nextIdx, now);  // het vong sau khi du 10 s
  uint16_t d = 0;
  if (!rd_.next(px_, d)) {  // du lieu hong giua chung: bo anh nay
    bad_.push_back(curFile_);
    return startAt(nextIdx, now);
  }
  shown_ = static_cast<uint16_t>((shown_ + 1) % frames_);
  nextAt_ += d;
  if (static_cast<int32_t>(now - nextAt_) > 0) nextAt_ = now + d;  // tre qua mot khung: khong don de bu
  return true;
}
