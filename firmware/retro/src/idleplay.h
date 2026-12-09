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
constexpr uint32_t kIdleBufBytes = kRvPixels * 2 + 64;  // bo dem + le can 64 byte
constexpr uint32_t kIdleKeepHeap = 40u * 1024u + 8192u;  // heap con lai toi thieu sau khi cap bo dem (40 KB + du phong)
constexpr uint32_t kIdleKeepBlock = 4096;                // khoi lien lon nhat con lai toi thieu

// Do sang trung binh 0..255 cua vung (x,y,w,h) trong bo dem RGB565 160x128 (vung bi kep vao khung; rong -> 0).
// Dung de chon mau chu gio tren anh: vung sang thi chu toi, vung toi thi chu trang.
int regionLuma(const uint16_t* px, int x, int y, int w, int h);
constexpr int kLumaBright = 140;  // >= nguong nay coi la nen sang

class IdlePlayer {
 public:
  typedef void* (*AllocFn)(size_t);
  typedef void (*FreeFn)(void*);
  typedef void (*HeapFn)(uint32_t& freeBytes, uint32_t& maxBlock);  // nullptr = khong kiem tra
  // alloc/free mac dinh la malloc/free (test thay de dem cap phat)
  explicit IdlePlayer(AllocFn a = nullptr, FreeFn f = nullptr, HeapFn h = nullptr);
  ~IdlePlayer() { leave(); }
  // Cap bo dem va mo anh dau choi duoc (giai khung dau ngay). Khong cap duoc / chua co anh / moi anh deu hong: active() = false.
  void enter(ImgStore& store, uint32_t now);
  void leave();  // tra bo dem, dong file
  // true khi khung moi vua vao bo dem (hoac da sang anh khac). Moi lan toi da giai mot khung.
  bool tick(uint32_t now);
  const uint16_t* pixels() const { return px_; }
  bool active() const { return active_; }  // false khi dang tim anh: UI tam hien dong ho la roi
  int file() const { return active_ ? curFile_ : -1; }  // file dang phat, -1 neu khong

 private:
  AllocFn alloc_;
  FreeFn free_;
  HeapFn heap_;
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
  bool searching_ = false;  // dang tim anh choi duoc, moi tick thu mot file
  size_t cand_ = 0, tries_ = 0;

  bool bad(int f) const;
  bool beginSearch(size_t first, uint32_t now);  // thu cac anh tu first, vong quanh, moi lan goi/tick mot file
  bool step(uint32_t now);                       // thu mot file; true = khung moi da vao bo dem
  void giveUp();                                 // het anh choi duoc: tra bo dem, dong file
};
