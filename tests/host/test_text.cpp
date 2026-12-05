#include <cassert>
#include <cstdio>
#include <string>
#include "text.h"

static int g_checks = 0;
#define EQ(in, max, want)                                                     \
  do {                                                                        \
    std::string got_ = cleanText((in), (max));                                \
    ++g_checks;                                                               \
    if (got_ != std::string(want)) {                                          \
      std::printf("FAIL dong %d: got [%s]\n", __LINE__, got_.c_str());        \
      return 1;                                                               \
    }                                                                         \
  } while (0)

int main() {
  // --- cac ca trong brief ---
  EQ("Tiếng Việt", 100, "Tiếng Việt");
  EQ("e\xCC\x82\xCC\x81", 100, "ế");               // NFD e + U+0302 + U+0301
  EQ("Chào 🌿 bạn", 100, "Chào bạn");
  EQ("a\xff" "b", 100, "ab");
  EQ("ạạ", 4, "ạ");
  EQ("a\nb", 100, "a\nb");

  // --- NFD: thu tu dau, hoa, ư/ơ, đ ---
  EQ("e\xCC\x81\xCC\x82", 100, "ế");               // thanh roi mu
  EQ("E\xCC\x82\xCC\x81", 100, "Ế");
  EQ("a\xCC\xA3\xCC\x82", 100, "ậ");               // nang roi mu (thu tu chuan NFD)
  EQ("a\xCC\x82\xCC\xA3", 100, "ậ");
  EQ("a\xCC\x86\xCC\x80", 100, "ằ");               // a + breve + grave
  EQ("u\xCC\x9B\xCC\x83", 100, "ữ");               // u + horn + tilde
  EQ("o\xCC\x9B\xCC\x89", 100, "ở");
  EQ("O\xCC\x9B", 100, "Ơ");
  EQ("U\xCC\x9B\xCC\xA3", 100, "Ự");
  EQ("y\xCC\x89", 100, "ỷ");
  EQ("i\xCC\x83", 100, "ĩ");
  EQ("\xC3\xAA\xCC\x81", 100, "ế");                // e-mu dung san + sac
  EQ("\xC6\xB0\xCC\x81", 100, "ứ");                // ư dung san + sac
  EQ("đ Đ", 100, "đ Đ");
  EQ("Vie\xCC\xA3\xCC\x82t Nam", 100, "Việt Nam");
  // dau khong ghep duoc thi bo, giu chu goc
  EQ("b\xCC\x81", 100, "b");
  EQ("a\xCC\x88", 100, "a");                       // diaeresis
  EQ("e\xCC\x81\xCC\x81", 100, "é");               // hai dau thanh: giu dau dau
  EQ("\xCC\x81" "a", 100, "a");                    // dau mo coi
  EQ("a\xCC\x82\xCC\x82", 100, "â");

  // --- tat ca 134 chu Viet di nguyen ---
  {
    const char* all =
        "àáâãèéêìíòóôõùúýăđĩũơưạảấầẩẫậắằẳẵặẹẻẽếềểễệỉịọỏốồổỗộớờởỡợụủứừửữựỳỵỷỹ"
        "ÀÁÂÃÈÉÊÌÍÒÓÔÕÙÚÝĂĐĨŨƠƯẠẢẤẦẨẪẬẮẰẲẴẶẸẺẼẾỀỂỄỆỈỊỌỎỐỒỔỖỘỚỜỞỠỢỤỦỨỪỬỮỰỲỴỶỸ";
    EQ(all, 1000, all);
  }
  EQ("… – — “ ” ‘ ’ • ° €", 100, "… – — “ ” ‘ ’ • ° €");
  EQ("~!\"#$%&'()*+,-./09:;<=>?@AZ[\\]^_`az{|}", 100,
     "~!\"#$%&'()*+,-./09:;<=>?@AZ[\\]^_`az{|}");

  // --- bo ky tu ngoai tap ---
  EQ("🌿", 100, "");
  EQ("a😀b", 100, "ab");
  EQ("a\xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x91\xA9z", 100, "az");  // emoji ZWJ
  EQ("a\xE2\x80\x8B" "b", 100, "ab");              // zero width space
  EQ("日本語abc", 100, "abc");
  EQ("Привет x", 100, "x");
  EQ("a\x01\x07\x1b[0m", 100, "a[0m");             // dieu khien bi bo
  EQ("a\x7f" "b", 100, "ab");
  EQ("\xC2\x80\xC2\x9F" "a", 100, "a");            // C1 control
  EQ("ñé", 100, "é");                              // n co dau ngoai tap -> bo
  EQ("a\xC2\xA0" "b", 100, "a b");                 // NBSP -> khoang trang

  // --- khoang trang va xuong dong ---
  EQ("a   b", 100, "a b");
  EQ("a \t \t b", 100, "a b");
  EQ("  a  ", 100, "a");
  EQ("  a  \n  b  ", 100, "a\nb");
  EQ("a\r\nb", 100, "a\nb");
  EQ("a\r\n\r\nb", 100, "a\n\nb");
  EQ("a\rb", 100, "ab");
  EQ("Chào 🌿 🌿 bạn", 100, "Chào bạn");
  EQ("a 🌿\nb", 100, "a\nb");                      // khoang trang thua truoc \n
  EQ("   \n   ", 100, "\n");
  EQ("   ", 100, "");

  // --- UTF-8 hong ---
  EQ("a\xE1\xBA" "b", 100, "ab");                  // 3 byte bi cat, theo sau ASCII
  EQ("a\xE1\xBA", 100, "a");                       // bi cat o cuoi chuoi
  EQ("a\xF0\x9F\x8C", 100, "a");                   // 4 byte bi cat o cuoi
  EQ("a\xC0\xAF" "b", 100, "ab");                  // overlong '/'
  EQ("a\xC0\x80" "b", 100, "ab");                  // overlong NUL
  EQ("a\xE0\x80\xAF" "b", 100, "ab");              // overlong 3 byte
  EQ("a\xF0\x80\x80\xAF" "b", 100, "ab");          // overlong 4 byte
  EQ("a\x80" "b", 100, "ab");                      // byte tiep noi le
  EQ("a\xBF\xBF" "b", 100, "ab");
  EQ("a\xED\xA0\x80" "b", 100, "ab");              // surrogate U+D800
  EQ("a\xED\xBF\xBF" "b", 100, "ab");              // surrogate U+DFFF
  EQ("a\xF4\x90\x80\x80" "b", 100, "ab");          // > U+10FFFF
  EQ("a\xF8\x88\x80\x80\x80" "b", 100, "ab");      // lead 5 byte
  EQ("a\xFE\xFF" "b", 100, "ab");
  EQ("\xE1\xBA\xBF" "\xE1\xBA", 100, "ế");         // chu dung roi bi cat
  EQ("\xE1\xBA" "\xE1\xBA\xBF", 100, "ế");         // dau cat roi chu dung (lead moi)
  EQ("e\xE1\xBA" "\xCC\x81", 100, "e");            // byte hong chan viec ghep dau
  EQ("a\xED\xA0\x80\xED\xB0\x80" "b", 100, "ab");  // cap surrogate kieu CESU-8

  // --- maxBytes ---
  EQ("abc", 0, "");
  EQ("", 0, "");
  EQ("", 100, "");
  EQ("abc", 2, "ab");
  EQ("abc", 3, "abc");
  EQ("ạ", 2, "");
  EQ("ạ", 3, "ạ");
  EQ("aạ", 3, "a");
  EQ("aạ", 4, "aạ");
  EQ("€€", 5, "€");
  EQ("…", 2, "");
  EQ("ab  cd", 3, "ab");                           // cat roi moi khong de khoang trang cuoi
  EQ("ab cd", 3, "ab");                            // "ab " -> bo khoang trang cuoi
  EQ("ab\n cd", 3, "ab\n");

  // --- dau vao 2000 byte toan chu co dau ---
  {
    std::string in;
    while (in.size() < 2000) in += "ệ";  // 3 byte
    std::string a = cleanText(in, 100);
    ++g_checks;
    assert(a.size() == 99);                         // 33 chu x 3 byte
    std::string b = cleanText(in, 5000);
    assert(b.size() == in.size() / 3 * 3);
    std::string c = cleanText(in, 1);
    assert(c.empty());
    std::string d;
    for (int i = 0; i < 1000; ++i) d += "ế";
    d = cleanText(std::string("e\xCC\x82\xCC\x81") + d, 2000);
    assert(d.size() == 1998);
    std::string e;
    for (int i = 0; i < 700; ++i) e += "e\xCC\x82\xCC\x81";   // 2100 byte NFD
    assert(cleanText(e, 2000).size() == 666 * 3);
    std::string f(2000, '\xff');
    assert(cleanText(f, 100).empty());
    std::string g(5000, ' ');
    assert(cleanText(g, 100).empty());
  }
  std::printf("test_text: %d kiem tra DAT\n", g_checks);
  return 0;
}
