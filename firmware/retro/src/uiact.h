// Thi hanh viec UI (UiAct) len WifiMgr: thuan tuy, test tren may. app.cpp goi sau MOI phim.
#pragma once
#include <cstdint>
#include "model.h"
#include "wifimgr.h"

// Thi hanh m.act roi dat ve None. Mang tim theo SSID (da qua cleanText) trong danh sach WifiMgr hien tai;
// khong con thi khong lam gi. Tra true neu cai dat Model doi (cfg.wifi) can luu.
bool applyUiAct(Model& m, WifiMgr& w, uint32_t now);
// Nap m.env.nets tu WifiMgr (SSID qua cleanText), chi gan khi khac.
void syncNets(Model& m, const WifiMgr& w);
