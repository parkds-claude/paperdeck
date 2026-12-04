// HangulAutomaton 호스트 단위테스트 — ESP32 불필요, 맥에서 g++로 실행.
//   빌드/실행: bash test/run_hangul_test.sh
//
// 검증 범위: 기본조합 / 단독자모 / 받침 / 겹받침 / 겹모음 / 받침 도둑질 /
//            쌍자음 / 연속 음절 / 백스페이스 / 조합 미리보기 / 한영 passthrough.
#include "hangul/HangulAutomaton.h"
#include <cstdio>
#include <string>

using hangul::HangulAutomaton;
using hangul::Result;

static int g_pass = 0, g_fail = 0;

static std::string u8(uint32_t cp) {
  char b[5];
  HangulAutomaton::encodeUtf8(cp, b);
  return cp ? std::string(b) : std::string();
}

// 두벌식 ASCII 시퀀스 → 한글 UTF-8 문자열(끝에서 flush).
// 한글 자모가 아닌 키는 조합 확정 후 리터럴로 통과(에디터 동작 모사).
static std::string typeKo(const char* keys) {
  HangulAutomaton ime;
  std::string out;
  for (const char* p = keys; *p; ++p) {
    Result r = ime.input(*p);
    if (!r.handled) {
      out += u8(ime.flush());
      out += *p;
      continue;
    }
    out += u8(r.commit);
  }
  out += u8(ime.flush());
  return out;
}

static void check(const char* keys, const char* expected, const char* label) {
  std::string got = typeKo(keys);
  bool ok = (got == expected);
  printf("%s  [%-16s] \"%s\" -> \"%s\"  기대=\"%s\"\n",
         ok ? "PASS" : "FAIL", label, keys, got.c_str(), expected);
  if (ok) g_pass++; else g_fail++;
}

// 조합 미리보기(composing)·백스페이스 시나리오를 단계별로 검증.
static void checkComposing(const char* label, HangulAutomaton& ime, const char* expected) {
  std::string got = u8(ime.composing());
  bool ok = (got == expected);
  printf("%s  [%-16s] composing=\"%s\"  기대=\"%s\"\n",
         ok ? "PASS" : "FAIL", label, got.c_str(), expected);
  if (ok) g_pass++; else g_fail++;
}

int main() {
  printf("=== HangulAutomaton 두벌식 단위테스트 ===\n\n");

  // ── 기본 조합 ──
  check("rk", "가", "기본 CV");
  check("dks", "안", "받침 CVC");
  check("gks", "한", "받침");

  // ── 단독 자모(미완성 → 호환 자모) ──
  check("r", "ㄱ", "단독 초성");
  check("k", "ㅏ", "단독 중성");

  // ── 종성이 다음 초성으로 분리 ──
  check("dkssud", "안녕", "안녕");
  check("gksrmf", "한글", "한글");

  // ── 겹모음 ──
  check("rhk", "과", "겹모음 ㅘ");
  check("rnj", "궈", "겹모음 ㅝ");
  check("rml", "긔", "겹모음 ㅢ");

  // ── 쌍자음 / 쌍받침 ──
  check("Rk", "까", "쌍자음 ㄲ");
  check("Tkd", "쌍", "쌍받침 초성 ㅆ");

  // ── 겹받침 ──
  check("rkfr", "갉", "겹받침 ㄺ");
  check("dksg", "않", "겹받침 ㄶ");
  check("djqt", "없", "겹받침 ㅄ");

  // ── 받침 도둑질(종성 → 다음 음절 초성) ──
  check("rkdk", "가아", "도둑질 ㅇ");
  check("dkfdk", "알아", "도둑질 ㄹ");

  // ── 연속 문장 ──
  check("dkssudgktpdy", "안녕하세요", "안녕하세요");

  // ── 한영 혼용: 비한글 키 passthrough (모드토글은 에디터 책임) ──
  check("rk 123", "가 123", "passthrough 공백숫자");

  // ── 조합 미리보기 단계 검증 ──
  printf("\n-- 조합 미리보기(라이브) --\n");
  {
    HangulAutomaton ime;
    ime.input('r'); checkComposing("미리보기 ㄱ", ime, "ㄱ");
    ime.input('k'); checkComposing("미리보기 가", ime, "가");
    ime.input('f'); checkComposing("미리보기 갈", ime, "갈");
    ime.input('r'); checkComposing("미리보기 갉", ime, "갉");
  }

  // ── 백스페이스(조합 영역 내부 되돌리기) --
  printf("\n-- 백스페이스 --\n");
  {
    HangulAutomaton ime;
    ime.input('r'); ime.input('k'); ime.input('f'); ime.input('r');  // 갉
    checkComposing("bs 시작 갉", ime, "갉");
    bool h1 = ime.backspace(); checkComposing("bs1 갈", ime, "갈");
    bool h2 = ime.backspace(); checkComposing("bs2 가", ime, "가");
    bool h3 = ime.backspace(); checkComposing("bs3 ㄱ", ime, "ㄱ");
    bool h4 = ime.backspace(); checkComposing("bs4 비움", ime, "");
    bool h5 = ime.backspace();  // 빈 상태
    bool okFlags = h1 && h2 && h3 && h4 && !h5;
    printf("%s  [%-16s] handled=%d%d%d%d / 빈상태=%d\n",
           okFlags ? "PASS" : "FAIL", "bs 반환값", h1, h2, h3, h4, h5);
    if (okFlags) g_pass++; else g_fail++;
  }
  {
    HangulAutomaton ime;
    ime.input('r'); ime.input('h'); ime.input('k');  // 과
    checkComposing("bs 겹모음 과", ime, "과");
    ime.backspace(); checkComposing("bs 겹모음→고", ime, "고");
  }

  // ── 버그 1: Shift 를 누른 채 친 글쇠(쌍자음 · ㅒㅖ 가 없는 글쇠) ──
  // macOS · Windows 두벌식처럼 대문자는 같은 자모로 친다.
  printf("\n-- Shift 를 누른 채 친 글쇠 --\n");
  check("TK", "싸", "ㅆ 뒤 Shift 모음");
  check("RKF", "깔", "ㄲ 뒤 Shift 모음·받침");
  check("JTK", "ㅓ싸", "모두 대문자");
  check("DKSSUD", "안녕", "대문자 문장");  // T·P 는 ㅆ·ㅖ 라서 뺐다. Caps Lock 은 InputMethod 가 다룬다.
  check("Gks", "한", "Shift ㅎ");

  // ── 버그 2: 모음만 친 뒤 자음 ──
  printf("\n-- 모음만 친 뒤 자음 --\n");
  check("kr", "ㅏㄱ", "ㅏ+ㄱ 끝");
  check("kr ", "ㅏㄱ ", "ㅏ+ㄱ+빈칸");
  check("krs", "ㅏㄱㄴ", "ㅏ+ㄱ+ㄴ");
  check("krk", "ㅏ가", "ㅏ+ㄱ+ㅏ");
  check("hkr", "ㅘㄱ", "ㅘ+ㄱ");
  {
    HangulAutomaton ime;
    ime.input('k');
    Result r = ime.input('r');
    bool ok = (u8(r.commit) == "ㅏ") && (u8(r.composing) == "ㄱ");
    printf("%s  [%-16s] commit=\"%s\" composing=\"%s\"\n", ok ? "PASS" : "FAIL",
           "ㅏ 확정 · ㄱ 조합", u8(r.commit).c_str(), u8(r.composing).c_str());
    if (ok) g_pass++; else g_fail++;
  }

  printf("\n결과: %d PASS, %d FAIL\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
