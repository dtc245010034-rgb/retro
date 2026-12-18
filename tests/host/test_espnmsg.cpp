#include <cstdio>
#include <cstring>
#include <initializer_list>
#include "espnmsg.h"

static int g_checks = 0;
#define CHECK(cond)                                                    \
  do {                                                                 \
    ++g_checks;                                                        \
    if (!(cond)) { std::printf("FAIL dong %d: %s\n", __LINE__, #cond); return 1; } \
  } while (0)

int main() {
  uint8_t buf[kEspnMaxLen];
  Msg o;
  for (uint8_t t : {PAIR_REQ, PAIR_OK}) {  // khu hoi
    Msg m; m.type = t; m.seq = 0xBEEF; m.ch = 11;
    for (int i = 0; i < 32; ++i) m.pub[i] = (uint8_t)(i * 7 + 1);
    CHECK(espnBuild(m, buf) == kEspnPairLen);
    CHECK(buf[0] == 1 && buf[1] == t && buf[2] == 0xEF && buf[3] == 0xBE);  // little-endian
    CHECK(espnParse(buf, kEspnPairLen, o));
    CHECK(o.type == t && o.seq == 0xBEEF && o.ch == 11 && std::memcmp(o.pub, m.pub, 32) == 0);
  }
  {  // PAIR_HOLD{ch} va PONG{}
    Msg h; h.type = PAIR_HOLD; h.seq = 9; h.ch = 6;
    CHECK(espnBuild(h, buf) == kEspnHoldLen && buf[1] == 5 && buf[4] == 6);
    CHECK(espnParse(buf, kEspnHoldLen, o) && o.type == PAIR_HOLD && o.seq == 9 && o.ch == 6);
    CHECK(!espnParse(buf, kEspnHoldLen - 1, o) && !espnParse(buf, kEspnHoldLen + 1, o));
    Msg p; p.type = PONG; p.seq = 0x1234;
    CHECK(espnBuild(p, buf) == kEspnPongLen && buf[1] == 6 && buf[2] == 0x34 && buf[3] == 0x12);
    CHECK(espnParse(buf, kEspnPongLen, o) && o.type == PONG && o.seq == 0x1234);
    CHECK(!espnParse(buf, kEspnPongLen - 1, o) && !espnParse(buf, kEspnPongLen + 1, o) && !espnParse(buf, 0, o));
  }
  {
    Msg m; m.type = SET; m.seq = 5; m.on = true; m.color = 6;
    CHECK(espnBuild(m, buf) == kEspnSetLen);
    CHECK(espnParse(buf, kEspnSetLen, o) && o.type == SET && o.seq == 5 && o.on && o.color == 6);
  }
  for (uint8_t why = 0; why <= 2; ++why) {
    Msg m; m.type = STATE; m.seq = 65535; m.on = false; m.color = 3; m.why = why;
    CHECK(espnBuild(m, buf) == kEspnStateLen);
    CHECK(espnParse(buf, kEspnStateLen, o) && o.type == STATE && o.seq == 65535 && !o.on && o.color == 3 && o.why == why);
  }
  // bi bo
  Msg m; m.type = SET; m.on = true; m.color = 1;
  espnBuild(m, buf);
  CHECK(!espnParse(buf, 0, o));
  CHECK(!espnParse(nullptr, 6, o));
  CHECK(!espnParse(buf, 3, o));
  CHECK(!espnParse(buf, kEspnSetLen - 1, o));
  CHECK(!espnParse(buf, kEspnSetLen + 1, o));
  uint8_t bad[kEspnMaxLen + 1]; std::memcpy(bad, buf, kEspnSetLen);
  bad[0] = 2; CHECK(!espnParse(bad, kEspnSetLen, o));      // sai ver
  bad[0] = 1; bad[1] = 9; CHECK(!espnParse(bad, kEspnSetLen, o));   // kieu la
  bad[1] = 0; CHECK(!espnParse(bad, kEspnSetLen, o));
  std::memcpy(bad, buf, kEspnSetLen); bad[5] = 7; CHECK(!espnParse(bad, kEspnSetLen, o));  // mau ngoai 0..6
  std::memcpy(bad, buf, kEspnSetLen); bad[4] = 2; CHECK(!espnParse(bad, kEspnSetLen, o));
  Msg st; st.type = STATE; espnBuild(st, buf); buf[6] = 3; CHECK(!espnParse(buf, kEspnStateLen, o));
  Msg bm; bm.type = 9; CHECK(espnBuild(bm, buf) == 0);
  bm.type = SET; bm.color = 7; CHECK(espnBuild(bm, buf) == 0);
  // parse hong khong sua out
  Msg keep; keep.seq = 77; CHECK(!espnParse(bad, 1, keep) && keep.seq == 77);
  std::printf("test_espnmsg: %d kiem tra DAT\n", g_checks);
  return 0;
}
