#include "text.h"

#include <stdint.h>
#include <vector>

namespace {

const uint32_t kBad = 0xFFFD;  // ky tu giu cho byte hong; chan viec ghep dau qua no

// 12 dang nguyen am x 6 thanh: khong dau, huyen, sac, hoi, nga, nang.
// Dang: a ă â e ê i o ô ơ u ư y (chi so 0..11).
enum Form { A, AW, AA, E, EE, I, O, OO, OH, U, UH, Y, kForms };
const uint16_t kVowel[kForms][6] = {
    {0x61, 0xE0, 0xE1, 0x1EA3, 0xE3, 0x1EA1},
    {0x103, 0x1EB1, 0x1EAF, 0x1EB3, 0x1EB5, 0x1EB7},
    {0xE2, 0x1EA7, 0x1EA5, 0x1EA9, 0x1EAB, 0x1EAD},
    {0x65, 0xE8, 0xE9, 0x1EBB, 0x1EBD, 0x1EB9},
    {0xEA, 0x1EC1, 0x1EBF, 0x1EC3, 0x1EC5, 0x1EC7},
    {0x69, 0xEC, 0xED, 0x1EC9, 0x129, 0x1ECB},
    {0x6F, 0xF2, 0xF3, 0x1ECF, 0xF5, 0x1ECD},
    {0xF4, 0x1ED3, 0x1ED1, 0x1ED5, 0x1ED7, 0x1ED9},
    {0x1A1, 0x1EDD, 0x1EDB, 0x1EDF, 0x1EE1, 0x1EE3},
    {0x75, 0xF9, 0xFA, 0x1EE7, 0x169, 0x1EE5},
    {0x1B0, 0x1EEB, 0x1EE9, 0x1EED, 0x1EEF, 0x1EF1},
    {0x79, 0x1EF3, 0xFD, 0x1EF7, 0x1EF9, 0x1EF5},
};

// Chu thuong -> chu hoa (chi cho cac chu trong bang tren).
uint32_t upperOf(uint32_t c) {
  if (c < 0x80 || (c >= 0xE0 && c <= 0xFE)) return c - 0x20;
  if (c == 0x103 || c == 0x129 || c == 0x169) return c - 1;
  if (c == 0x1A1) return 0x1A0;
  if (c == 0x1B0) return 0x1AF;
  return c - 1;  // U+1EA0..U+1EF9: hoa la so chan, thuong la so le ngay sau
}

struct Vowel {
  int form;
  int tone;
  bool upper;
};

bool findVowel(uint32_t c, Vowel& v) {
  for (int f = 0; f < kForms; ++f) {
    for (int t = 0; t < 6; ++t) {
      uint32_t lo = kVowel[f][t];
      if (c == lo) { v = {f, t, false}; return true; }
      if (c == upperOf(lo)) { v = {f, t, true}; return true; }
    }
  }
  return false;
}

// Dau thanh: 0300 huyen, 0301 sac, 0309 hoi, 0303 nga, 0323 nang. Tra 1..5 hoac 0.
int toneOfMark(uint32_t c) {
  switch (c) {
    case 0x300: return 1;
    case 0x301: return 2;
    case 0x309: return 3;
    case 0x303: return 4;
    case 0x323: return 5;
    default: return 0;
  }
}

// Dau mu (0302), trang (0306), rau (031B) len dang nguyen am; -1 neu khong ghep duoc.
int applyShape(int form, uint32_t mark) {
  if (mark == 0x302) return form == A ? AA : form == E ? EE : form == O ? OO : -1;
  if (mark == 0x306) return form == A ? AW : -1;
  if (mark == 0x31B) return form == O ? OH : form == U ? UH : -1;
  return -1;
}

// Giai ma UTF-8 chat che. Byte hong, overlong, surrogate, > U+10FFFF thanh kBad.
void decode(const std::string& s, std::vector<uint32_t>& out) {
  const size_t n = s.size();
  size_t i = 0;
  out.reserve(n);
  while (i < n) {
    unsigned char b = (unsigned char)s[i];
    if (b < 0x80) { out.push_back(b); ++i; continue; }
    int len = 0;
    uint32_t c = 0, minv = 0;
    if (b >= 0xC2 && b <= 0xDF) { len = 2; c = b & 0x1F; minv = 0x80; }
    else if (b >= 0xE0 && b <= 0xEF) { len = 3; c = b & 0x0F; minv = 0x800; }
    else if (b >= 0xF0 && b <= 0xF4) { len = 4; c = b & 0x07; minv = 0x10000; }
    else { out.push_back(kBad); ++i; continue; }  // 80..C1, F5..FF
    size_t j = i + 1;
    int got = 1;
    while (got < len && j < n && ((unsigned char)s[j] & 0xC0) == 0x80) {
      c = (c << 6) | ((unsigned char)s[j] & 0x3F);
      ++j;
      ++got;
    }
    if (got < len || c < minv || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) {
      out.push_back(kBad);
      i = j;  // bo qua phan da doc, byte la dung ke tiep duoc xet lai
      continue;
    }
    out.push_back(c);
    i = j;
  }
}

bool isAllowedOther(uint32_t c) {
  switch (c) {
    case 0x111: case 0x110:                    // đ Đ
    case 0x2026: case 0x2013: case 0x2014:     // … – —
    case 0x201C: case 0x201D: case 0x2018: case 0x2019:  // “ ” ‘ ’
    case 0x2022: case 0xB0: case 0x20AC:       // • ° €
      return true;
    default:
      return false;
  }
}

void putUtf8(std::string& s, uint32_t c) {
  if (c < 0x80) {
    s += (char)c;
  } else if (c < 0x800) {
    s += (char)(0xC0 | (c >> 6));
    s += (char)(0x80 | (c & 0x3F));
  } else {
    s += (char)(0xE0 | (c >> 12));
    s += (char)(0x80 | ((c >> 6) & 0x3F));
    s += (char)(0x80 | (c & 0x3F));
  }
}

size_t utf8Len(uint32_t c) { return c < 0x80 ? 1 : c < 0x800 ? 2 : 3; }

}  // namespace

std::string cleanText(const std::string& in, size_t maxBytes) {
  std::string out;
  if (maxBytes == 0 || in.empty()) return out;

  std::vector<uint32_t> cps;
  decode(in, cps);

  size_t bytes = 0;
  bool pendingSpace = false;
  bool lineStart = true;

  // emit: them 1 ky tu da chap nhan, theo luat khoang trang va gioi han byte.
  // Tra false khi het cho.
  auto emit = [&](uint32_t c) -> bool {
    if (c == ' ') {
      if (!lineStart) pendingSpace = true;
      return true;
    }
    if (c == '\n') {
      pendingSpace = false;
      if (bytes + 1 > maxBytes) return false;
      out += '\n';
      ++bytes;
      lineStart = true;
      return true;
    }
    size_t need = utf8Len(c) + (pendingSpace ? 1 : 0);
    if (bytes + need > maxBytes) return false;
    if (pendingSpace) { out += ' '; ++bytes; pendingSpace = false; }
    putUtf8(out, c);
    bytes += utf8Len(c);
    lineStart = false;
    return true;
  };

  const size_t n = cps.size();
  for (size_t i = 0; i < n; ++i) {
    uint32_t c = cps[i];
    uint32_t outc = 0;  // 0 = bo

    Vowel v;
    if (findVowel(c, v)) {
      // Nuot cac dau ghep ngay sau (mu/trang/rau/thanh, thu tu bat ky).
      while (i + 1 < n && cps[i + 1] >= 0x300 && cps[i + 1] <= 0x36F) {
        uint32_t m = cps[++i];
        int t = toneOfMark(m);
        if (t) {
          if (v.tone == 0) v.tone = t;
        } else {
          int f = applyShape(v.form, m);
          if (f >= 0) v.form = f;
        }
      }
      uint32_t lo = kVowel[v.form][v.tone];
      outc = v.upper ? upperOf(lo) : lo;
    } else if (c >= 0x20 && c <= 0x7E) {
      outc = c;  // ASCII in duoc
    } else if (c == '\n') {
      outc = '\n';
    } else if (c == '\t' || c == 0xA0) {
      outc = ' ';
    } else if (isAllowedOther(c)) {
      outc = c;
    }
    if (outc && !emit(outc)) break;
  }
  return out;
}
