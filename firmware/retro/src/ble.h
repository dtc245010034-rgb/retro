// BLE tren dock (Task 22): dich vu GATT nhan/tra cac dong JSON img_* nhu USB. Chi chay tren board.
// Callback BLE (task cua stack) chi day byte vao hang doi 4 KB va dat bien volatile; moi viec khac (LineReader,
// handleLine, notify, ngat ket noi cu, quang ba lai) lam trong bleLoop o vong lap chinh.
// Ma ghep (passkey) chi di vao Model::env.ble de ve len man dock; khong bao gio ra Serial/log/status.
#pragma once
#include <cstdint>
#include "model.h"
#include "proto.h"

#ifdef ARDUINO
// Bat BLE. false = khong du heap (>= 46 + 40 + 8 KB trong va khoi lien lon nhat >= 32 KB) hoac BLE.begin loi; BLE van tat.
bool bleStart();
// Tat BLE: BLE.end(false) (giu controller cho lan bat sau). Goi khi roi trang, vao man cho, hoac het 120 s ranh.
void bleStop();
bool bleActive();
// Con byte BLE chua doc: vong chinh bo delay de khong tre them.
bool blePending();
// Moi vong lap khi BLE dang bat: nap m.env.ble, ngat ket noi cu (moi nhat thang), quang ba lai, doc hang doi ->
// LineReader -> handleLine(Chan::Ble) -> notify tung goi <= 244 byte, huy phien tai neu ket noi mat, tu tat sau 120 s ranh.
void bleLoop(Model& m, ProtoHost& host, uint32_t now);
#endif
