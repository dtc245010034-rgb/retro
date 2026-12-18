// ESP-NOW tren dock (chi tren board): noi loi thuan tuy (devices, espnmsg) voi radio + PSA crypto.
// Callback nhan (task Wi-Fi) chi chep goi vao hang doi co dinh; moi xu ly nam trong espnLoop (appLoop).
// Khoa bi mat X25519 va LMK khong bao gio ra Serial/log/status.
#pragma once
#ifdef ARDUINO
#include <cstdint>
#include "model.h"

// Khoi dong sau netInit (Wi-Fi da o che do STA). ch = kenh ban dau; 0 = kenh luu lan cuoi (mac dinh 1).
// Nap so thiet bi tu NVS ("devs"), them lai peer co LMK. false neu esp_now_init loi (Model.env.devs van rong).
bool espnStart(uint8_t ch);
// Doi kenh ESP-NOW (1..13): cap nhat peer; chua noi router thi dat luon kenh radio.
void espnSetChannel(uint8_t ch);
// Kenh ESP-NOW hien tai (1..13) va so thiet bi da ghep: net.cpp dung de noi lai router chi o kenh nay.
uint8_t espnChannel();
size_t espnDeviceCount();
// Thi hanh viec UI (DevToggle/DevColor/DevForget/DevPairOpen/DevPairAccept/DevPairReject). Goi sau moi phim voi UiAct truoc applyUiAct.
void espnAct(const UiAct& a, uint32_t now);
// Moi vong: theo kenh router (m.env.chan), xu ly goi nhan, hang lenh, cua so ghep; nap m.env.devs va m.pair*.
// flashOk = false: khong ghi NVS luc nay (dang nhan anh).
void espnLoop(Model& m, uint32_t now, bool flashOk = true);
#endif
