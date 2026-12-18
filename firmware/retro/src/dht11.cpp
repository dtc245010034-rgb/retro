#include "dht11.h"

void dht11Pack(const uint16_t highUs[kDhtBits], uint8_t out[5]) {
  for (int i = 0; i < 5; ++i) out[i] = 0;
  for (int i = 0; i < kDhtBits; ++i)
    if (highUs[i] > kDhtOneUs) out[i / 8] |= (uint8_t)(0x80 >> (i % 8));
}

bool dht11Decode(const uint8_t b[5], float& t, float& h) {
  if ((uint8_t)(b[0] + b[1] + b[2] + b[3]) != b[4]) return false;
  const float hum = b[0] + b[1] * 0.1f;
  float tmp = (b[2] & 0x7F) + (b[3] & 0x7F) * 0.1f;  // DHT11 doi moi: bit 7 cua byte 3 la dau am
  if (b[3] & 0x80) tmp = -tmp;
  if (hum < 1.0f || hum > 100.0f || tmp < -40.0f || tmp > 80.0f) return false;
  t = tmp;
  h = hum;
  return true;
}
