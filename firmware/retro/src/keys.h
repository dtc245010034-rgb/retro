// Doc 3 nut thanh su kien Key: chong doi, giu OK thanh Back. Thuan tuy, test tren may.
#pragma once
#include <cstdint>
#include "model.h"

// Bit cua raw: bit 0 = tren, bit 1 = OK, bit 2 = duoi; 1 = dang bam.
constexpr uint8_t kBtnUp = 1, kBtnOk = 2, kBtnDown = 4;

class KeyDecoder {
 public:
  static constexpr uint32_t kDebounceMs = 30;
  static constexpr uint32_t kLongMs = 600;  // giu OK >= 600 ms la Back (khop Model)

  // Goi lien tuc voi trang thai tho cua nut. Tra true va ghi out khi co su kien; moi lan goi toi da mot su kien,
  // su kien con lai (nhieu nut doi cung luc) ra o lan goi sau. Tren/duoi: luc nhan. OK: luc nha neu giu ngan;
  // giu du kLongMs thi ra Back ngay luc do (mot lan), luc nha khong ra gi.
  bool update(uint8_t raw, uint32_t now, Key& out);

 private:
  uint8_t stable_ = 0;     // trang thai da qua chong doi
  uint8_t cand_ = 0;       // trang thai tho lan doc truoc
  uint32_t since_[3] = {}; // luc bit i cua cand_ doi lan cuoi
  uint32_t okDownAt_ = 0;
  bool okLong_ = false;    // da phat Back cho lan giu OK nay
};
