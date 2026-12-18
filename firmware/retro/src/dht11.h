// Giai ma DHT11 thuan tuy (test tren may). Phan doc chan nam o board.cpp.
// Thay thu vien DHT: thu vien do tat ngat ca luc doc va dem thoi gian bang so vong lap, tren C6 moi lan cho
// xung keo dai ~50 ms khi cam bien tra loi hong -> vuot watchdog ngat 300 ms -> dock tu reset (coredump 2026-12-18).
#pragma once
#include <cstdint>

constexpr int kDhtBits = 40;
constexpr uint32_t kDhtOneUs = 40;  // muc cao > 40 us la bit 1 (DHT11: 0 ~ 26-28 us, 1 ~ 70 us)

// Doi do dai muc cao (us) cua 40 bit thanh 5 byte.
void dht11Pack(const uint16_t highUs[kDhtBits], uint8_t out[5]);
// Kiem tong va doi ra do C / %; false neu sai tong hoac ngoai khoang hop ly (do am < 1 % coi la cam bien
// chet: 40 bit 0 co tong dung). Khi false khong doi t, h.
bool dht11Decode(const uint8_t b[5], float& t, float& h);
