#include "idleplay.h"
#include <cstdlib>

IdlePlayer::IdlePlayer(AllocFn a, FreeFn f, HeapFn h) : alloc_(a ? a : std::malloc), free_(f ? f : std::free), heap_(h) {}

bool IdlePlayer::bad(int f) const {
  for (int b : bad_) if (b == f) return true;
  return false;
}

void IdlePlayer::enter(ImgStore& store, uint32_t now) {
  leave();
  store_ = &store;
  bad_.clear();
  if (!store.mounted() || store.items().empty()) return;
  if (heap_) {  // giu heap cho tai thoi tiet HTTPS: khong du thi dung dong ho la roi
    uint32_t fr = 0, mb = 0;
    heap_(fr, mb);
    if (fr < kIdleBufBytes + kIdleKeepHeap || mb < kIdleBufBytes + kIdleKeepBlock) return;
  }
  // can le 64 byte cho an toan voi lv_canvas
  raw_ = alloc_(kIdleBufBytes);
  if (!raw_) return;
  px_ = reinterpret_cast<uint16_t*>((reinterpret_cast<uintptr_t>(raw_) + 63) & ~static_cast<uintptr_t>(63));
  // bat dau tu anh ke sau anh da phat lan truoc
  size_t first = 0;
  const std::vector<ImgItem>& it = store.items();
  for (size_t i = 0; i < it.size(); ++i)
    if (it[i].file == lastFile_) first = (i + 1) % it.size();
  beginSearch(first, now);
}

void IdlePlayer::leave() {
  active_ = false;
  searching_ = false;
  curFile_ = -1;
  if (store_) store_->closeReader();
  store_ = nullptr;
  if (raw_) free_(raw_);
  raw_ = nullptr;
  px_ = nullptr;
}

void IdlePlayer::giveUp() {
  active_ = false;
  searching_ = false;
  curFile_ = -1;
  if (store_) store_->closeReader();
  if (raw_) free_(raw_);  // khong co anh nao choi duoc: tra 40 KB cho heap
  raw_ = nullptr;
  px_ = nullptr;
}

bool IdlePlayer::beginSearch(size_t first, uint32_t now) {
  if (!store_ || !px_) { giveUp(); return false; }
  searching_ = true;
  cand_ = first;
  tries_ = store_->items().size();
  return step(now);
}

// Mot file moi lan: tick khong bao gio mo/giai nen hon mot khung.
bool IdlePlayer::step(uint32_t now) {
  while (tries_ > 0) {
    const size_t n = store_->items().size();
    if (n == 0) break;
    const size_t i = cand_ % n;
    cand_ = i + 1;
    --tries_;
    const int f = store_->items()[i].file;
    if (bad(f)) continue;  // da biet hong: khong ton cong mo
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
      searching_ = false;
      return true;
    }
    bad_.push_back(f);
    active_ = false;  // bo dem co the dang do (khung dau xoa nen roi hong): dong ho la roi cho den khi co anh
    if (tries_ == 0) giveUp();  // vua thu file cuoi
    return false;               // file ke tiep de tick sau
  }
  giveUp();
  return false;
}

bool IdlePlayer::tick(uint32_t now) {
  if (searching_) return step(now);
  if (!active_) return false;
  const size_t n = store_->items().size();
  if (store_->readerFile() != curFile_) {  // file bi xoa luc dang phat: anh ke sau da don len vi tri idx_
    return n ? beginSearch(idx_ % n, now) : (giveUp(), false);
  }
  const uint32_t el = now - start_;
  const size_t nextIdx = n ? (idx_ + 1) % n : 0;
  if (el >= kIdleMaxMs) return beginSearch(nextIdx, now);
  if (frames_ <= 1) return el >= kIdleStillMs ? beginSearch(nextIdx, now) : false;
  if (static_cast<int32_t>(now - nextAt_) < 0) return false;
  if (shown_ == frames_ - 1u && el >= kIdleStillMs) return beginSearch(nextIdx, now);  // het vong sau khi du 10 s
  uint16_t d = 0;
  if (!rd_.next(px_, d)) {  // du lieu hong giua chung: bo anh nay
    bad_.push_back(curFile_);
    active_ = false;
    return beginSearch(nextIdx, now);
  }
  shown_ = static_cast<uint16_t>((shown_ + 1) % frames_);
  nextAt_ += d;
  if (static_cast<int32_t>(now - nextAt_) > 0) nextAt_ = now + d;  // tre qua mot khung: khong don de bu
  return true;
}

int regionLuma(const uint16_t* px, int x, int y, int w, int h) {
  const int W = static_cast<int>(kRvW), H = static_cast<int>(kRvH);
  int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
  int x1 = x + w > W ? W : x + w, y1 = y + h > H ? H : y + h;
  if (!px || x1 <= x0 || y1 <= y0) return 0;
  uint32_t sum = 0, n = 0;
  for (int yy = y0; yy < y1; yy += 2)
    for (int xx = x0; xx < x1; xx += 2) {
      const uint16_t c = px[yy * W + xx];
      const uint32_t r = (c >> 11) * 255 / 31, g = ((c >> 5) & 63) * 255 / 63, b = (c & 31) * 255 / 31;
      sum += (r * 77 + g * 150 + b * 29) >> 8;
      ++n;
    }
  return static_cast<int>(sum / n);
}
