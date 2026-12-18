// Goi tin ESP-NOW giua dock va cong tac: thuan tuy, little-endian, khong phu thuoc phan cung.
// Goi sai ver, sai co, sai kieu hoac gia tri ngoai khoang deu bi bo (espnParse tra false).
#pragma once
#include <cstddef>
#include <cstdint>

constexpr uint8_t kEspnVer = 1;
constexpr uint8_t kColorCount = 7;  // trang, do, cam, vang, xanh la, xanh duong, tim
// PAIR_HOLD{ch}: dock -> cong tac, khong ma hoa, ngay khi nhan PAIR_REQ trong cua so ghep: cong tac dung do kenh, khoa kenh ch.
// PONG{}: dock -> cong tac, ma hoa, tra moi STATE why=0/1: bang chung dock con giai ma duoc (ack tang MAC thi khong).
enum EspnType : uint8_t { PAIR_REQ = 1, PAIR_OK = 2, SET = 3, STATE = 4, PAIR_HOLD = 5, PONG = 6 };
enum EspnWhy : uint8_t { WHY_PERIODIC = 0, WHY_BUTTON = 1, WHY_REPLY = 2 };

// Kich thuoc tren day (byte): Hdr 4; PAIR_REQ/PAIR_OK 4+32+1; SET 4+2; STATE 4+3; PAIR_HOLD 4+1; PONG 4.
constexpr size_t kEspnHdr = 4;
constexpr size_t kEspnPairLen = 37, kEspnSetLen = 6, kEspnStateLen = 7, kEspnHoldLen = 5, kEspnPongLen = 4;
constexpr size_t kEspnMaxLen = kEspnPairLen;

// Mot goi da giai ma. Truong nao khong thuoc kieu thi bo qua.
struct Msg {
  uint8_t type = 0;
  uint16_t seq = 0;
  uint8_t pub[32] = {0};  // PAIR_REQ, PAIR_OK
  uint8_t ch = 0;         // PAIR_REQ, PAIR_OK, PAIR_HOLD: kenh Wi-Fi
  bool on = false;        // SET, STATE
  uint8_t color = 0;      // SET, STATE: 0..6
  uint8_t why = 0;        // STATE: EspnWhy
};

bool espnParse(const uint8_t* d, size_t n, Msg& out);
// Ghi goi vao out (>= kEspnMaxLen byte), tra so byte; 0 neu kieu/gia tri khong hop le.
size_t espnBuild(const Msg& m, uint8_t* out);
