// Gio: doi epoch UTC sang gio dia phuong co dinh UTC+7 (khong co gio mua he) va noi suy giay giua hai lan dong bo.
// Thuan tuy: khong Arduino, khong exception. millis() tran qua 0 duoc xu ly bang so sanh co dau.
#pragma once
#include <cstdint>
#include <string>

struct LocalTime { int minutes; int dow; int day, month, year; };  // minutes: phut ke tu 0:00; dow 0 = Chu nhat

LocalTime toLocal(int64_t epochUtc);            // UTC+7 co dinh
std::string dateLabel(const LocalTime& t);      // "T5 3/12", Chu nhat "CN 7/12"

// Chon nguon moi nhat: NTP va PC deu ghi moc (epoch, millis) moi; lan ghi sau cung thang.
class TimeSource {
 public:
  void fromNtp(int64_t epoch, uint32_t now) { set(epoch, now); }
  void fromPc(int64_t epoch, uint32_t now) { set(epoch, now); }
  bool valid() const { return valid_; }
  // Epoch tai thoi diem now (giay, lam tron xuong), noi suy tu moc gan nhat. Chua co nguon thi 0.
  int64_t epochAt(uint32_t now) const;
  // Dat lai moc ve (epochAt(now), now) de khoang cach luon nho (< 24,8 ngay, gioi han so sanh co dau). Khong doi epochAt.
  void rebase(uint32_t now);

 private:
  void set(int64_t epoch, uint32_t now) { base_ = epoch; at_ = now; valid_ = true; }
  int64_t base_ = 0;
  uint32_t at_ = 0;
  bool valid_ = false;
};
