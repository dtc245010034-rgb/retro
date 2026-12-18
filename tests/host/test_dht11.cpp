#include <cmath>
#include <cstdio>
#include "dht11.h"

static int g_checks = 0, g_fail = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { std::printf("FAIL dong %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

static void bitsOf(const uint8_t b[5], uint16_t hi[kDhtBits], uint16_t zero = 27, uint16_t one = 70) {
  for (int i = 0; i < kDhtBits; ++i) hi[i] = (b[i / 8] & (0x80 >> (i % 8))) ? one : zero;
}

int main() {
  float t = -99, h = -99;
  {  // 62 %, 27,1 do: tong dung
    const uint8_t b[5] = {62, 0, 27, 1, 90};
    uint16_t hi[kDhtBits]; bitsOf(b, hi);
    uint8_t got[5]; dht11Pack(hi, got);
    CHECK(got[0] == 62 && got[1] == 0 && got[2] == 27 && got[3] == 1 && got[4] == 90);
    CHECK(dht11Decode(got, t, h) && std::fabs(t - 27.1f) < 0.01f && std::fabs(h - 62.0f) < 0.01f);
  }
  {  // nguong: 40 us la 0, 41 us la 1
    const uint8_t b[5] = {0xFF, 0, 0, 0, 0};
    uint16_t hi[kDhtBits]; bitsOf(b, hi, 40, 41);
    uint8_t got[5]; dht11Pack(hi, got);
    CHECK(got[0] == 0xFF && got[1] == 0);
  }
  {  // sai tong: khong doi t, h
    const uint8_t b[5] = {62, 0, 27, 1, 91};
    t = 1.5f; h = 2.5f;
    CHECK(!dht11Decode(b, t, h) && t == 1.5f && h == 2.5f);
  }
  {  // cam bien chet: 40 bit 0 co tong dung nhung khong hop le
    const uint8_t b[5] = {0, 0, 0, 0, 0};
    CHECK(!dht11Decode(b, t, h));
  }
  {  // nhiet am: bit 7 byte 3
    const uint8_t b[5] = {50, 0, 2, 0x85, (uint8_t)(50 + 2 + 0x85)};
    CHECK(dht11Decode(b, t, h) && std::fabs(t + 2.5f) < 0.01f);
  }
  {  // do am > 100: loai
    const uint8_t b[5] = {120, 0, 20, 0, 140};
    CHECK(!dht11Decode(b, t, h));
  }
  std::printf("test_dht11: %d kiem tra, %d loi\n", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
