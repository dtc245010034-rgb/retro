#include "clock.h"

namespace {
constexpr int64_t kOffsetSec = 7 * 3600;  // UTC+7, khong doi gio mua
constexpr int64_t kDaySec = 86400;
}  // namespace

// Thuat toan ngay theo lich Gregory (chuyen ngay so tu 1970-01-01 sang y/m/d), khong dung mktime/localtime.
LocalTime toLocal(int64_t epochUtc) {
  const int64_t local = epochUtc + kOffsetSec;
  int64_t days = local / kDaySec;
  int64_t secs = local % kDaySec;
  if (secs < 0) { secs += kDaySec; days -= 1; }

  const int64_t z = days + 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const int64_t doe = z - era * 146097;
  const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  int64_t y = yoe + era * 400;
  const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int64_t mp = (5 * doy + 2) / 153;
  const int64_t d = doy - (153 * mp + 2) / 5 + 1;
  const int64_t m = mp < 10 ? mp + 3 : mp - 9;
  if (m <= 2) y += 1;

  const int64_t dow = ((days + 4) % 7 + 7) % 7;  // 1970-01-01 la thu Nam (4)
  LocalTime t;
  t.minutes = static_cast<int>(secs / 60);
  t.dow = static_cast<int>(dow);
  t.day = static_cast<int>(d);
  t.month = static_cast<int>(m);
  t.year = static_cast<int>(y);
  return t;
}

std::string dateLabel(const LocalTime& t) {
  std::string s = t.dow == 0 ? std::string("CN") : "T" + std::to_string(t.dow + 1);
  s += " " + std::to_string(t.day) + "/" + std::to_string(t.month);
  return s;
}

int64_t TimeSource::epochAt(uint32_t now) const {
  if (!valid_) return 0;
  const int32_t ms = static_cast<int32_t>(now - at_);  // so sanh co dau: dung khi millis() tran
  int64_t s = ms / 1000;
  if (ms < 0 && ms % 1000 != 0) s -= 1;  // lam tron xuong ca khi truoc moc
  return base_ + s;
}

void TimeSource::rebase(uint32_t now) {
  if (!valid_) return;
  const int32_t ms = static_cast<int32_t>(now - at_);
  int64_t s = ms / 1000;
  if (ms < 0 && ms % 1000 != 0) s -= 1;
  base_ += s;
  at_ += static_cast<uint32_t>(s * 1000);  // giu phan le ms; cong modulo 2^32 dung ca khi s am
}
