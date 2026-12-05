#include "keys.h"

bool KeyDecoder::update(uint8_t raw, uint32_t now, Key& out) {
  raw &= kBtnUp | kBtnOk | kBtnDown;
  for (int i = 0; i < 3; ++i) {
    const uint8_t bit = (uint8_t)(1u << i);
    if ((raw ^ cand_) & bit) { cand_ ^= bit; since_[i] = now; }
  }
  // giu OK du lau: Back ngay luc do
  if ((stable_ & kBtnOk) && !okLong_ && (uint32_t)(now - okDownAt_) >= kLongMs) {
    okLong_ = true;
    out = Key::Back;
    return true;
  }
  for (int i = 0; i < 3; ++i) {
    const uint8_t bit = (uint8_t)(1u << i);
    if (!((cand_ ^ stable_) & bit) || (uint32_t)(now - since_[i]) < kDebounceMs) continue;
    stable_ ^= bit;
    const bool down = stable_ & bit;
    if (bit == kBtnOk) {
      if (down) { okDownAt_ = now; okLong_ = false; continue; }
      if (okLong_) { okLong_ = false; continue; }
      out = Key::Ok;
      return true;
    }
    if (down) { out = bit == kBtnUp ? Key::Up : Key::Down; return true; }
  }
  return false;
}
