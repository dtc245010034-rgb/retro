// Loc chu truoc khi ve len man hinh: chi giu cac ky tu co trong font.
// Tap cho phep: ASCII in duoc, '\n', 134 chu Viet (hoa va thuong), va
// "… – — “ ” ‘ ’ • ° €". Phan con lai bi bo.
#pragma once
#include <cstddef>
#include <string>

// Nhan UTF-8 bat ky (ke ca hong), tra UTF-8 sach:
//  - chu Viet dang NFD (chu + dau roi) duoc ghep thanh NFC, dau theo thu tu nao cung duoc
//  - ky tu ngoai tap (emoji, chu khac, dieu khien tru '\n', UTF-8 hong) bi bo
//  - chuoi space/tab gop thanh 1 space, bo space dau/cuoi moi dong, "\r\n" thanh "\n"
//  - do dai ket qua <= maxBytes byte, khong bao gio cat giua mot ky tu
std::string cleanText(const std::string& in, size_t maxBytes);
