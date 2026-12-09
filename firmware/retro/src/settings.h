// Cai dat nguoi dung: kiem gia tri (thuan tuy, test tren may) va luu vao NVS (chi tren board).
#pragma once
#include "model.h"

// Dua moi muc ve gia tri hop le. Moi muc doc lap: muc sai ve mac dinh cua chinh no, muc khac giu nguyen.
//   brightness < 5 -> 5 (den nen khong tat han); theme ngoai 0..2 -> 0; clock ngoai 0..1 -> 0 (0 = 24 gio, 1 = 12 gio);
//   idleClock ngoai 0..5 -> 0 (0 = goc duoi phai, 1 = giua, 2 = an, 3 = duoi trai, 4 = tren trai, 5 = tren phai);
//   idleSec chi nhan 0 (tat) / 30 / 60 / 300, gia tri khac -> 60;
//   tempOffset NaN hoac ngoai [-10, 10] -> 0, con lai lam tron 0,1 do;
//   lat ngoai [-90, 90] / lon ngoai [-180, 180] / NaN -> mac dinh (Ha Noi), lam tron 4 chu so; city qua cleanText (24 byte), rong -> "Hà Nội".
Settings sanitize(Settings s);

// So sanh tung muc (tempOffset theo 0,1 do).
bool sameSettings(const Settings& a, const Settings& b);

#ifdef ARDUINO
// NVS namespace "retro", moi muc mot khoa: mat dien giua luc ghi chi mat muc dang ghi, muc do ve mac dinh khi doc.
Settings loadSettings();
// Chi ghi khoa co gia tri khac lan luu truoc (do mon flash). Caller tu hoan 2 s sau lan doi cuoi.
// Tra false neu ghi NVS loi (caller thu lai sau).
bool saveSettings(const Settings& s);
// Xoa namespace "spike" do ban thu suc chua de lai (neu co).
void clearSpikeNvs();
#endif
