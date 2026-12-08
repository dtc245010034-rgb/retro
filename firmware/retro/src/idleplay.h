// Phat anh o man cho (Task 18): chon anh theo thu tu items(), giai nen tung khung vao bo dem 40960 byte.
// Khong dung header Arduino/LVGL: bien dich duoc tren host (UI dua bo dem len lv_canvas).
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>
#include "imgstore.h"
#include "rv.h"

constexpr uint32_t kIdleStillMs = 10000;  // anh tinh / thoi gian toi thieu moi anh
constexpr uint32_t kIdleMaxMs = 30000;    // anh dong bi cat o day

class IdlePlayer {
 public:
  typedef void* (*AllocFn)(size_t);
  typedef void (*FreeFn)(void*);
  // alloc/free mac dinh la malloc/free (test thay de dem cap phat)
  explicit IdlePlayer(AllocFn a = nullptr, FreeFn f = nullptr);
  ~IdlePlayer() { leave(); }
  // Cap bo dem va mo anh dau choi duoc (giai khung dau ngay). Khong cap duoc / chua co anh / moi anh deu hong: active() = false.
  void enter(ImgStore& store, uint32_t now);
  void leave();  // tra bo dem, dong file
  // true khi khung moi vua vao bo dem (hoac da sang anh khac). Moi lan toi da giai mot khung.
  bool tick(uint32_t now);
  const uint16_t* pixels() const { return px_; }
  bool active() const { return active_; }
  int file() const { return active_ ? curFile_ : -1; }  // file dang phat, -1 neu khong

 private:
  AllocFn alloc_;
  FreeFn free_;
  void* raw_ = nullptr;
  uint16_t* px_ = nullptr;
  ImgStore* store_ = nullptr;
  bool active_ = false;
  RvReader rd_;
  int curFile_ = -1, lastFile_ = -1;
  size_t idx_ = 0;
  uint32_t start_ = 0, nextAt_ = 0;
  uint16_t frames_ = 0, shown_ = 0;
  std::vector<int> bad_;

  bool bad(int f) const;
  bool startAt(size_t first, uint32_t now);  // thu tung anh tu first, vong quanh; true = co anh phat duoc
};
