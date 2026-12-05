// Giao dien LVGL cua dock: ve 5 trang, danh sach/chi tiet thong bao, menu Cai dat va man cho la roi tu Model.
// Phu thuoc lvgl + font + icon; khong cham phan cung (man hinh, nut, mang) - caller cung cap lv_display.
#pragma once
#include <cstdint>
#include "model.h"

// Goi mot lan sau lv_init() va sau khi da tao lv_display (mac dinh 160x128, RGB565). Dung kieu ve va man hinh goc.
void uiInit();

// Dong bo giao dien theo Model. Goi moi vong lap truoc lv_timer_handler(); chi ve lai khi thu gi hien ra doi.
// uiSync NHAN Model& KHONG const va ghi lai (hop dong voi Model):
//   m.itemCount = so muc cua danh sach hien tai (thong bao, thiet bi, 5 muc Cai dat; 0 voi trang khong co danh sach),
//   m.scrollMax = so dong cuon duoc cua chi tiet thong bao (do tu layout that), 0 neu khong o chi tiet,
//   kep m.sel vao [0, itemCount-1] (0 neu rong) va m.scroll vao [0, scrollMax],
//   dong chi tiet (m.detail=false) neu thong bao khong con.
// Model khong tu kep sel khi itemCount co lai nho di: viec do nam o day.
void uiSync(Model& m, uint32_t now);
