// In ra tap ky tu ma cleanText cho phep (nguon su that duy nhat cho font): dang khoang cho lv_font_conv.
// Dung: allowed_chars          -> "0x20-0x7E,0xC0,..." (moi ky tu in duoc va chu Viet, ... – — “ ” ‘ ’ • ° €)
//       allowed_chars count    -> so ky tu
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "text.h"

static std::string utf8(unsigned cp) {
  std::string s;
  if (cp < 0x80) s += (char)cp;
  else if (cp < 0x800) { s += (char)(0xC0 | (cp >> 6)); s += (char)(0x80 | (cp & 0x3F)); }
  else { s += (char)(0xE0 | (cp >> 12)); s += (char)(0x80 | ((cp >> 6) & 0x3F)); s += (char)(0x80 | (cp & 0x3F)); }
  return s;
}

int main(int argc, char** argv) {
  std::vector<unsigned> ok;
  for (unsigned cp = 0x20; cp <= 0x2100; ++cp) {
    if (cp >= 0xD800 && cp < 0xE000) continue;
    std::string s = utf8(cp);
    // chu NFD khong thuoc tap vi ghep thanh ky tu khac; mot ky tu rieng le phai giu nguyen
    if (cp == 0x20 || cleanText(s, 8) == s) ok.push_back(cp);  // dau cach dung rieng bi cat nen cho phep thang
  }
  if (argc > 1 && !strcmp(argv[1], "count")) { std::printf("%zu\n", ok.size()); return 0; }
  size_t i = 0;
  bool first = true;
  while (i < ok.size()) {
    size_t j = i;
    while (j + 1 < ok.size() && ok[j + 1] == ok[j] + 1) ++j;
    std::printf(first ? "0x%X" : ",0x%X", ok[i]);
    if (j > i) std::printf("-0x%X", ok[j]);
    first = false;
    i = j + 1;
  }
  std::printf("\n");
  return 0;
}
