#include "espnmsg.h"
#include <cstring>

static size_t lenOf(uint8_t type) {
  switch (type) {
    case PAIR_REQ: case PAIR_OK: return kEspnPairLen;
    case SET: return kEspnSetLen;
    case STATE: return kEspnStateLen;
    case PAIR_HOLD: return kEspnHoldLen;
    case PONG: return kEspnPongLen;
    default: return 0;
  }
}

bool espnParse(const uint8_t* d, size_t n, Msg& out) {
  if (!d || n < kEspnHdr || d[0] != kEspnVer) return false;
  const size_t want = lenOf(d[1]);
  if (want == 0 || n != want) return false;
  Msg m;
  m.type = d[1];
  m.seq = static_cast<uint16_t>(d[2] | (d[3] << 8));
  switch (m.type) {
    case PAIR_REQ: case PAIR_OK:
      std::memcpy(m.pub, d + 4, 32);
      m.ch = d[36];
      break;
    case PAIR_HOLD:
      m.ch = d[4];
      break;
    case PONG:
      break;
    case SET:
      if (d[4] > 1 || d[5] >= kColorCount) return false;
      m.on = d[4] != 0; m.color = d[5];
      break;
    case STATE:
      if (d[4] > 1 || d[5] >= kColorCount || d[6] > WHY_REPLY) return false;
      m.on = d[4] != 0; m.color = d[5]; m.why = d[6];
      break;
  }
  out = m;
  return true;
}

size_t espnBuild(const Msg& m, uint8_t* out) {
  const size_t n = lenOf(m.type);
  if (n == 0 || !out) return 0;
  if ((m.type == SET || m.type == STATE) && m.color >= kColorCount) return 0;
  if (m.type == STATE && m.why > WHY_REPLY) return 0;
  out[0] = kEspnVer; out[1] = m.type;
  out[2] = static_cast<uint8_t>(m.seq & 0xFF); out[3] = static_cast<uint8_t>(m.seq >> 8);
  switch (m.type) {
    case PAIR_REQ: case PAIR_OK:
      std::memcpy(out + 4, m.pub, 32);
      out[36] = m.ch;
      break;
    case PAIR_HOLD:
      out[4] = m.ch;
      break;
    case PONG:
      break;
    case SET:
      out[4] = m.on ? 1 : 0; out[5] = m.color;
      break;
    case STATE:
      out[4] = m.on ? 1 : 0; out[5] = m.color; out[6] = m.why;
      break;
  }
  return n;
}
