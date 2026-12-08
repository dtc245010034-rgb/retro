#include "rv.h"

bool RvReader::getByte(uint8_t& b) {
  if (bufPos_ >= bufLen_) {
    bufLen_ = src_->read(buf_, sizeof(buf_));
    bufPos_ = 0;
    if (bufLen_ == 0) return false;
  }
  b = buf_[bufPos_++];
  ++pos_;
  return true;
}

bool RvReader::getU16(uint16_t& v) {
  uint8_t a, b;
  if (!getByte(a) || !getByte(b)) return false;
  v = (uint16_t)(a | (b << 8));
  return true;
}

bool RvReader::readHeader() {
  if (!src_->rewind()) return false;
  bufLen_ = bufPos_ = 0;
  pos_ = 0;
  total_ = (uint32_t)src_->size();
  uint8_t m[4];
  for (int i = 0; i < 4; ++i)
    if (!getByte(m[i])) return false;
  if (m[0] != 'R' || m[1] != 'V' || m[2] != '1' || m[3] != 0) return false;
  uint16_t w, h, n, fl;
  if (!getU16(w) || !getU16(h) || !getU16(n) || !getU16(fl)) return false;
  if (w != kRvW || h != kRvH || n < 1 || n > kRvMaxFrames || fl != 0) return false;
  nFrames_ = n;
  return true;
}

bool RvReader::open(RvSrc& src) {
  src_ = &src;
  idx_ = 0;
  nFrames_ = 0;
  err_ = false;
  return readHeader();
}

// px = nullptr: chi kiem tra.
bool rvDecodeFrame(RvReader& r, uint16_t* px, uint16_t& delayMs) {
  if (r.idx_ >= r.nFrames_) {  // het khung: quay ve dau
    if (!r.readHeader()) return false;
    r.idx_ = 0;
  }
  uint16_t delay, lo, hi;
  if (!r.getU16(delay) || !r.getU16(lo) || !r.getU16(hi)) return false;
  uint32_t len = (uint32_t)lo | ((uint32_t)hi << 16);
  if (r.nFrames_ == 1 ? (delay != 0 && (delay < 20 || delay > 10000)) : (delay < 20 || delay > 10000)) return false;
  if (r.pos_ > r.total_ || len > r.total_ - r.pos_) return false;  // nguon co the tra nhieu hon size(): khong de tru tran so
  const uint32_t end = r.pos_ + len;
  if (px && r.idx_ == 0)
    for (uint32_t i = 0; i < kRvPixels; ++i) px[i] = 0;
  uint32_t p = 0;
  while (r.pos_ < end) {
    uint8_t c;
    if (!r.getByte(c)) return false;
    uint32_t k = (c < 0x80 ? (c & 0x3F) : (c & 0x7F)) + 1;
    if (p + k > kRvPixels) return false;
    if (c < 0x40) {
      p += k;
    } else if (c < 0x80) {
      uint16_t v;
      if (r.pos_ + 2 > end || !r.getU16(v)) return false;
      if (px)
        for (uint32_t i = 0; i < k; ++i) px[p + i] = v;
      p += k;
    } else {
      if (r.pos_ + 2 * k > end) return false;
      for (uint32_t i = 0; i < k; ++i) {
        uint16_t v;
        if (!r.getU16(v)) return false;
        if (px) px[p + i] = v;
      }
      p += k;
    }
  }
  if (p != kRvPixels || r.pos_ != end) return false;
  ++r.idx_;
  if (r.idx_ >= r.nFrames_ && r.pos_ != r.total_) return false;  // thua byte cuoi file
  delayMs = delay;
  return true;
}

bool RvReader::next(uint16_t* px, uint16_t& delayMs) {
  if (!src_ || !px || err_) return false;
  if (!rvDecodeFrame(*this, px, delayMs)) { err_ = true; return false; }
  return true;
}

bool rvValidate(RvSrc& src, uint16_t& frames) {
  RvReader r;
  if (!r.open(src)) return false;
  for (uint16_t i = 0; i < r.frames(); ++i) {
    uint16_t d;
    if (!rvDecodeFrame(r, nullptr, d)) return false;
  }
  frames = r.frames();
  return true;
}
