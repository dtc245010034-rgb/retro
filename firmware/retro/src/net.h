// Radio Wi-Fi (chi tren board): thi hanh lenh cua WifiMgr, giu NVS namespace "wifi", cap nhat Model::env.
// Su kien WiFi.onEvent chay tren task khac: chi ghi vao hang doi co dinh (khong cap phat heap), appLoop xu ly.
// Mat khau nam trong NVS (flash chua ma hoa) va bo nho; khong bao gio in ra log.
#pragma once
#ifdef ARDUINO
#include <cstdint>
#include <string>
#include "clock.h"
#include "model.h"
#include "wifimgr.h"

void netInit(WifiMgr& w);  // doc mang da luu tu NVS vao w, dang ky su kien, dat che do STA
// Moi vong appLoop: xu ly su kien, thi hanh tick(), cap nhat env, luu NVS khi danh sach doi, xu ly ket qua quet.
// Khi co mang: configTime (NTP) mot lan, roi nap gio NTP vao ts (2 s/lan den khi co gio, sau do 60 s/lan).
// emit gui mot dong ra USB (su kien "wifi", "scan").
void netLoop(WifiMgr& w, Env& env, TimeSource& ts, uint32_t now, void (*emit)(const std::string&));
bool netScanning();  // dang quet (hoac cho quet): radio doi kenh, ESP-NOW khong dat lai kenh luc nay
bool netScan(bool wifiOn);  // bat dau quet khong chan; false neu Wi-Fi tat hoac khong quet duoc
#endif
