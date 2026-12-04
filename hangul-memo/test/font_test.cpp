// BitmapFont · Utf8 시험. run_tests.sh 가 작은 글꼴을 만들어 HMF_TEST_FONT 로 넘긴다.
#include "editor/Utf8.h"
#include "font/BitmapFont.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

static int g_pass = 0, g_fail = 0;
static void ok(bool cond, const char* label, int line) {
  if (cond) { ++g_pass; } else { ++g_fail; printf("FAIL  [%s] (줄 %d)\n", label, line); }
}
#define OK(cond, label) ok((cond), (label), __LINE__)

static int inkCount(const font::Glyph& g, int height) {
  int n = 0;
  for (int i = 0; i < g.stride * height; ++i)
    for (int b = 0; b < 8; ++b) n += (g.bits[i] >> b) & 1;
  return n;
}

static void testFont(const std::vector<uint8_t>& data) {
  font::BitmapFont f;
  OK(!f.loaded(), "처음엔 비어 있음");
  OK(f.load(data.data(), data.size()), "불러오기");
  OK(f.cellHeight() == 35 && f.baseline() == 28 && f.lineHeight() == 40, "칸 · 기준선 · 줄 간격");
  OK(f.has('A') && f.has(' ') && f.has(0xAC00) && f.has(0xD7A3) && f.has(0x25A1), "있는 글자");
  OK(!f.has(0xAC04) && !f.has(0x4E00) && !f.has(0x1F600), "없는 글자");

  font::Glyph a = f.glyph('A');
  OK(a.bits != nullptr && a.advance > 10 && a.advance < 30 && a.stride == (a.width + 7) / 8, "A 모양");
  OK(inkCount(a, f.cellHeight()) > 30, "A 에 잉크");
  font::Glyph sp = f.glyph(' ');
  OK(sp.advance > 3 && inkCount(sp, f.cellHeight()) == 0, "빈칸은 비어 있음");
  font::Glyph ga = f.glyph(0xAC00);
  OK(ga.advance >= 24 && ga.advance <= 30 && inkCount(ga, f.cellHeight()) > 60, "가");
  font::Glyph missing = f.glyph(0x4E00);
  font::Glyph box = f.glyph(0x25A1);
  OK(missing.bits == box.bits && missing.advance == box.advance, "없는 글자는 □");
  OK(f.advance('\n') == 0 && f.advance('\t') == 0 && f.advance(0) == 0, "제어 글자 폭 0");
  OK(f.advance(0xAC00) == ga.advance, "advance()");
  // 비트맵이 자료 안에 있다
  const uint8_t* end = data.data() + data.size();
  OK(ga.bits >= data.data() && ga.bits + ga.stride * f.cellHeight() <= end, "비트맵 자리 안전");

  // 망가진 자료
  font::BitmapFont g;
  std::vector<uint8_t> bad = data;
  bad[0] = 'X';
  OK(!g.load(bad.data(), bad.size()), "머리 틀림");
  OK(!g.load(data.data(), 20), "너무 짧음");
  OK(!g.load(data.data(), data.size() - 1), "비트맵이 잘림");
  bad = data;
  bad[10] = 0xFF;  // 범위 수를 크게
  bad[11] = 0x7F;
  OK(!g.load(bad.data(), bad.size()), "범위 수가 자료보다 큼");
  OK(!g.load(nullptr, 100), "빈 자료");
}

static void testUtf8() {
  std::string s = "가A\n똠😀é";
  std::vector<uint32_t> cps = editor::decodeUtf8(s);
  OK(cps.size() == 6 && cps[0] == 0xAC00 && cps[1] == 'A' && cps[2] == '\n' && cps[3] == 0xB620 &&
     cps[4] == 0x1F600 && cps[5] == 0xE9, "UTF-8 읽기");
  OK(editor::encodeUtf8(cps) == s, "UTF-8 쓰기");
  std::vector<uint32_t> bad = editor::decodeUtf8(std::string("a\xFF" "b\xE0\x80", 5));
  // 깨진 바이트는 한 바이트마다 U+FFFD 하나(E0 80 → 둘)
  OK(bad.size() == 5 && bad[0] == 'a' && bad[1] == 0xFFFD && bad[2] == 'b' && bad[3] == 0xFFFD &&
     bad[4] == 0xFFFD, "깨진 바이트");
  std::vector<uint32_t> overlong = editor::decodeUtf8(std::string("\xC0\xAF", 2));
  OK(overlong.size() == 2 && overlong[0] == 0xFFFD, "지나치게 긴 부호");
  std::vector<uint32_t> sur = editor::decodeUtf8(std::string("\xED\xA0\x80", 3));
  OK(!sur.empty() && sur[0] == 0xFFFD, "서로게이트");
  std::vector<uint32_t> bom = editor::decodeUtf8(std::string("\xEF\xBB\xBFok", 5));
  OK(bom.size() == 2 && bom[0] == 'o', "BOM 버림");
  OK(editor::encodeUtf8(editor::decodeUtf8("")).empty(), "빈 글");
}

int main() {
  testUtf8();
  const char* path = getenv("HMF_TEST_FONT");
  if (!path) {
    printf("FAIL  [HMF_TEST_FONT 없음]\n");
    return 1;
  }
  std::ifstream in(path, std::ios::binary);
  std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  OK(!data.empty(), "시험 글꼴 읽음");
  if (!data.empty()) testFont(data);
  printf("결과: %d PASS, %d FAIL\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
