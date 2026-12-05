// Phan cung cua dock: man ST7735, 3 nut, den nen PWM, coi thu dong, DHT11. Chi bien dich tren board.
#pragma once
#ifdef ARDUINO
#include <cstdint>
#include "model.h"

void boardInit();                         // chan, SPI, man (xoay 3), den nen, coi o LOW, DHT
bool boardKey(Key& out, uint32_t now);    // mot su kien nut moi lan goi (KeyDecoder)
void boardBacklight(uint8_t v);           // 5..255
void boardBeep(uint16_t ms);              // 2,7 kHz, khong chan
void boardSense(float& t, float& h);      // NaN khi doc loi; doc that toi da 2 s mot lan
// Day mot vung anh len man. px la RGB565 big-endian (da dao byte), (x2-x1+1)*(y2-y1+1) diem.
void boardPush(int x1, int y1, int x2, int y2, const uint16_t* px);
#endif
