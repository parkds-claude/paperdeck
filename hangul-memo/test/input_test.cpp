// 입력 단계 시험: KeyMap(배열) · ReportDecoder(보고서) · InputMethod(한/영 타자).
// 키보드 보고서를 흉내 내어 실제로 치는 것과 같은 차례로 넣는다.
#include "input/InputMethod.h"
#include "input/KeyMap.h"
#include "input/ReportDecoder.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace input;

static int g_pass = 0, g_fail = 0;

static void ok(bool cond, const char* label, int line) {
  if (cond) {
    ++g_pass;
  } else {
    ++g_fail;
    printf("FAIL  [%s] (줄 %d)\n", label, line);
  }
}
#define OK(cond, label) ok((cond), (label), __LINE__)

static void eq(const std::string& got, const std::string& want, const char* label, int line) {
  if (got == want) {
    ++g_pass;
  } else {
    ++g_fail;
    printf("FAIL  [%s] (줄 %d) \"%s\"  기대=\"%s\"\n", label, line, got.c_str(), want.c_str());
  }
}
#define EQ(got, want, label) eq((got), (want), (label), __LINE__)

static std::string u8(uint32_t cp) {
  if (!cp) return std::string();
  char b[5];
  hangul::HangulAutomaton::encodeUtf8(cp, b);
  return std::string(b);
}
static std::string u8(const std::u32string& s) {
  std::string o;
  for (char32_t c : s) o += u8((uint32_t)c);
  return o;
}

// ── 시험용 US 배열 표(시험 대상 코드와 따로 적었다) ──
static const char* const UNSHIFTED = "abcdefghijklmnopqrstuvwxyz1234567890";
static const char* const SHIFTED = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()";
struct Punct { uint8_t usage; char base; char shifted; };
static const Punct PUNCT[] = {
    {0x2C, ' ', ' '}, {0x2D, '-', '_'}, {0x2E, '=', '+'}, {0x2F, '[', '{'},
    {0x30, ']', '}'}, {0x31, '\\', '|'}, {0x33, ';', ':'}, {0x34, '\'', '"'},
    {0x35, '`', '~'}, {0x36, ',', '<'}, {0x37, '.', '>'}, {0x38, '/', '?'},
};

static bool usageOf(char c, uint8_t* usage, bool* shift) {
  for (int i = 0; i < 36; ++i) {
    if (UNSHIFTED[i] == c) { *usage = (uint8_t)(0x04 + i); *shift = false; return true; }
    if (SHIFTED[i] == c) { *usage = (uint8_t)(0x04 + i); *shift = true; return true; }
  }
  for (const Punct& p : PUNCT) {
    if (p.base == c) { *usage = p.usage; *shift = false; return true; }
    if (p.shifted == c) { *usage = p.usage; *shift = true; return true; }
  }
  return false;
}

static uint8_t modBit(uint8_t usage) {
  return (usage >= 0xE0 && usage <= 0xE7) ? (uint8_t)(1u << (usage - 0xE0)) : 0;
}

// ── 키보드 + 편집기 흉내 ──
struct Sim {
  ReportDecoder dec;
  InputMethod im;
  std::u32string buf;
  size_t cur = 0;
  uint32_t pre = 0;
  uint8_t mods = 0;
  std::vector<uint8_t> held;
  std::vector<Output> outs;
  std::string shortcuts;  // 받은 단축키 글쇠

  explicit Sim(const Options& o = Options()) : im(o) {}

  void apply(const Output& o) {
    for (int i = 0; i < o.textLen; ++i) buf.insert(buf.begin() + (long)cur++, (char32_t)o.text[i]);
    switch (o.cmd) {
      case Command::Backspace: if (cur > 0) buf.erase(--cur, 1); break;
      case Command::Delete: if (cur < buf.size()) buf.erase(cur, 1); break;
      case Command::Enter: buf.insert(buf.begin() + (long)cur++, U'\n'); break;
      case Command::Tab: buf.insert(buf.begin() + (long)cur++, U'\t'); break;
      case Command::Left: if (cur > 0) --cur; break;
      case Command::Right: if (cur < buf.size()) ++cur; break;
      case Command::Home: cur = 0; break;
      case Command::End: cur = buf.size(); break;
      case Command::Shortcut: shortcuts += o.shortcut; break;
      default: break;
    }
    pre = o.preedit;
    outs.push_back(o);
  }
  void report() {
    uint8_t k[6] = {0, 0, 0, 0, 0, 0};
    for (size_t i = 0; i < held.size() && i < 6; ++i) k[i] = held[i];
    KeyDown ev[ReportDecoder::MAX_EVENTS];
    int n = dec.feed(mods, k, ev);
    for (int i = 0; i < n; ++i) apply(im.key(ev[i]));
  }
  void down(uint8_t u) {
    if (modBit(u)) mods |= modBit(u); else held.push_back(u);
    report();
  }
  void up(uint8_t u) {
    if (modBit(u)) {
      mods &= (uint8_t)~modBit(u);
    } else {
      for (size_t i = 0; i < held.size(); ++i) if (held[i] == u) { held.erase(held.begin() + (long)i); break; }
    }
    report();
  }
  void tap(uint8_t u) { down(u); up(u); }
  void chord(uint8_t mod, uint8_t u) { down(mod); tap(u); up(mod); }
  // ASCII 를 US 배열로 친다. 대문자 · 윗글자는 왼쪽 Shift 를 눌렀다 뗀다. '\n' 은 Enter.
  void type(const char* s) {
    for (const char* p = s; *p; ++p) {
      if (*p == '\n') { tap(USAGE_ENTER); continue; }
      uint8_t u = 0; bool sh = false;
      if (!usageOf(*p, &u, &sh)) { printf("시험 오류: '%c' 를 칠 수 없다\n", *p); ++g_fail; continue; }
      if (sh) chord(USAGE_LSHIFT, u); else tap(u);
    }
  }
  // 글 + 조합 글자([ ] 안) + 커서 자리
  std::string screen() const {
    std::string s = u8(buf.substr(0, cur));
    if (pre) s += "[" + u8(pre) + "]";
    return s + u8(buf.substr(cur));
  }
  std::string text() const { return u8(buf); }
  // 마지막 출력(없으면 빈 출력)
  Output last() const { return outs.empty() ? Output() : outs.back(); }
  // 보고서를 그대로 보낸다(여러 키를 한 보고서에 · ErrorRollOver 흉내)
  void raw(uint8_t m, const std::vector<uint8_t>& keys) {
    mods = m;
    held = keys;
    report();
  }
};

static const std::vector<uint8_t> ERR = {1, 1, 1, 1, 1, 1};

static void testSameReportAndErrors() {
  // 한 보고서에 새 글쇠 둘(빠른 타자): 칸 차례대로 조합
  Sim s;
  s.tap(USAGE_LANG1);
  s.raw(0, {0x0A, 0x0E});  // g, k
  s.raw(0, {});
  EQ(s.screen(), "[하]", "한 보고서에 ㅎ ㅏ");
  s.raw(MOD_LSHIFT, {0x17, 0x0E});  // Shift + t, k
  s.raw(0, {});
  EQ(s.screen(), "하[싸]", "한 보고서에 Shift + ㅆ ㅏ");

  // ErrorRollOver 동안 오른쪽 Alt 를 눌렀다 뗐다 → 한/영 전환을 잃지 않는다
  Sim e;
  e.raw(0, {0x04, 0x05, 0x06, 0x07, 0x08, 0x09});
  e.raw(MOD_RALT, ERR);
  e.raw(0, ERR);
  e.raw(0, {});
  OK(e.im.mode() == Mode::Ko, "ErrorRollOver 속 오른쪽 Alt");
  EQ(e.text(), "abcdef", "ErrorRollOver 앞 글자");

  // ErrorRollOver 뒤: 그 전부터 누르던 키는 다시 내지 않고 새 키만 낸다
  Sim f;
  f.raw(0, {0x04});
  f.raw(0, ERR);
  f.raw(0, {0x04, 0x05});
  f.raw(0, {});
  EQ(f.text(), "ab", "ErrorRollOver 뒤 새 키만");
}

static void testReconnect() {
  // 연결이 끊기면 펌웨어는 dec.reset() 과 im.flush() 를 부른다
  Sim s;
  s.tap(USAGE_LANG1);
  s.type("rk");
  s.down(0x16);  // s 를 누른 채 끊김
  EQ(s.screen(), "[간]", "끊기기 전 조합");
  s.dec.reset();
  s.apply(s.im.flush());
  EQ(s.screen(), "간", "끊길 때 조합 확정");
  s.report();  // 다시 붙은 첫 보고서에 s 가 아직 눌려 있다
  EQ(s.screen(), "간[ㄴ]", "다시 붙으면 누르던 키도 새 키");
  OK(s.im.mode() == Mode::Ko, "한/영 상태는 유지");
}

static void testCapsStateAcrossModes() {
  // Caps Lock 상태는 모드와 상관없이 바뀐다(실제 키보드 불과 같다). 영문에만 걸린다.
  Sim c;
  c.tap(USAGE_LANG1);
  c.tap(USAGE_CAPSLOCK);
  OK(c.im.capsLock(), "한글 모드에서도 Caps 상태는 바뀜");
  c.type("rk");
  EQ(c.screen(), "[가]", "한글은 Caps 와 무관");
  c.tap(USAGE_LANG1);
  c.type("a");
  EQ(c.text(), "가A", "영문으로 오면 Caps 적용");
}

static void testKeyMap() {
  for (int i = 0; i < 26; ++i) {
    Key k = mapUsage((uint8_t)(0x04 + i), false);
    Key K = mapUsage((uint8_t)(0x04 + i), true);
    OK(k.kind == KeyKind::Char && k.ch == 'a' + i && k.letter, "영문 소문자");
    OK(K.kind == KeyKind::Char && K.ch == 'A' + i && K.letter, "영문 대문자");
  }
  for (int i = 26; i < 36; ++i) {
    Key k = mapUsage((uint8_t)(0x04 + i), false);
    Key K = mapUsage((uint8_t)(0x04 + i), true);
    OK(k.kind == KeyKind::Char && k.ch == UNSHIFTED[i] && !k.letter, "숫자");
    OK(K.kind == KeyKind::Char && K.ch == SHIFTED[i] && !K.letter, "숫자 윗글자");
  }
  for (const Punct& p : PUNCT) {
    Key k = mapUsage(p.usage, false);
    Key K = mapUsage(p.usage, true);
    OK(k.kind == KeyKind::Char && k.ch == p.base && !k.letter, "기호");
    OK(K.kind == KeyKind::Char && K.ch == p.shifted && !K.letter, "기호 윗글자");
  }
  OK(mapUsage(0x28, false).kind == KeyKind::Enter, "Enter");
  OK(mapUsage(0x58, false).kind == KeyKind::Enter, "숫자판 Enter");
  OK(mapUsage(0x29, false).kind == KeyKind::Escape, "Esc");
  OK(mapUsage(0x2A, false).kind == KeyKind::Backspace, "Backspace");
  OK(mapUsage(0x2B, false).kind == KeyKind::Tab, "Tab");
  OK(mapUsage(0x4C, false).kind == KeyKind::Delete, "Delete");
  OK(mapUsage(0x4A, false).kind == KeyKind::Home, "Home");
  OK(mapUsage(0x4D, false).kind == KeyKind::End, "End");
  OK(mapUsage(0x4B, false).kind == KeyKind::PageUp, "PageUp");
  OK(mapUsage(0x4E, false).kind == KeyKind::PageDown, "PageDown");
  OK(mapUsage(0x4F, false).kind == KeyKind::Right, "오른쪽");
  OK(mapUsage(0x50, false).kind == KeyKind::Left, "왼쪽");
  OK(mapUsage(0x51, false).kind == KeyKind::Down, "아래");
  OK(mapUsage(0x52, false).kind == KeyKind::Up, "위");
  OK(mapUsage(0x39, false).kind == KeyKind::CapsLock, "Caps Lock");
  OK(mapUsage(0x90, false).kind == KeyKind::Lang, "한/영");
  OK(mapUsage(0x91, false).kind == KeyKind::None, "한자 무시");
  OK(mapUsage(0x3A, false).kind == KeyKind::None, "F1 무시");
  OK(mapUsage(0x00, false).kind == KeyKind::None, "빈 칸");
  for (uint8_t u = 0xE0; u <= 0xE6; ++u) OK(mapUsage(u, false).kind == KeyKind::Modifier, "수정 키");
  OK(mapUsage(0xE7, false).kind == KeyKind::Modifier, "수정 키 GUI");
  // 숫자판
  const char* pad = "123456789";
  for (int i = 0; i < 9; ++i) {
    Key k = mapUsage((uint8_t)(0x59 + i), false);
    OK(k.kind == KeyKind::Char && k.ch == pad[i], "숫자판 숫자");
  }
  OK(mapUsage(0x62, false).ch == '0' && mapUsage(0x63, false).ch == '.', "숫자판 0 .");
  OK(mapUsage(0x54, false).ch == '/' && mapUsage(0x55, false).ch == '*', "숫자판 / *");
  OK(mapUsage(0x56, false).ch == '-' && mapUsage(0x57, false).ch == '+', "숫자판 - +");
  // 되풀이
  OK(isRepeatable(0x04) && isRepeatable(0x2C) && isRepeatable(0x2A), "되풀이: 글자 · 빈칸 · 지우기");
  OK(isRepeatable(0x4F) && isRepeatable(0x4C) && isRepeatable(0x28), "되풀이: 화살표 · Delete · Enter");
  OK(!isRepeatable(0x39) && !isRepeatable(0x90) && !isRepeatable(0x29), "되풀이 아님: Caps · 한영 · Esc");
  OK(!isRepeatable(0xE1) && !isRepeatable(0xE6) && !isRepeatable(0x3A) && !isRepeatable(0), "되풀이 아님: 수정 키 · F1");
}

static void testDecoder() {
  ReportDecoder d;
  KeyDown ev[ReportDecoder::MAX_EVENTS];
  uint8_t r0[6] = {0, 0, 0, 0, 0, 0};
  uint8_t rA[6] = {0x04, 0, 0, 0, 0, 0};
  uint8_t rAB[6] = {0x04, 0x05, 0, 0, 0, 0};
  uint8_t rB[6] = {0x05, 0, 0, 0, 0, 0};
  uint8_t rBC[6] = {0x05, 0x06, 0, 0, 0, 0};
  uint8_t rErr[6] = {0x01, 0x01, 0x01, 0x01, 0x01, 0x01};
  uint8_t rDup[6] = {0x07, 0x07, 0, 0, 0, 0};

  int n = d.feed(0, rA, ev);
  OK(n == 1 && ev[0].usage == 0x04 && ev[0].modifiers == 0, "한 키 누름");
  OK(d.heldKey() == 0x04, "누르고 있는 키 A");
  n = d.feed(0, rA, ev);
  OK(n == 0, "같은 보고서는 새 키 없음");
  n = d.feed(0, rAB, ev);
  OK(n == 1 && ev[0].usage == 0x05, "롤오버: B 만 새로");
  OK(d.heldKey() == 0x05, "누르고 있는 키 B");
  n = d.feed(0, rB, ev);
  OK(n == 0 && d.heldKey() == 0x05, "A 뗌");
  n = d.feed(0, rBC, ev);
  OK(n == 1 && ev[0].usage == 0x06, "롤오버: C");
  n = d.feed(0, rB, ev);
  OK(n == 0 && d.heldKey() == 0, "마지막 키를 떼면 되풀이 멈춤");
  n = d.feed(0, r0, ev);
  OK(n == 0 && d.heldKey() == 0, "모두 뗌");

  n = d.feed(0, rAB, ev);
  OK(n == 2 && ev[0].usage == 0x04 && ev[1].usage == 0x05, "한 보고서에 두 키: 칸 차례");
  d.feed(0, r0, ev);

  d.feed(0, rA, ev);
  n = d.feed(0, rErr, ev);
  OK(n == 0, "ErrorRollOver 버림");
  n = d.feed(0, rAB, ev);
  OK(n == 1 && ev[0].usage == 0x05, "ErrorRollOver 뒤 상태 유지");
  d.feed(0, r0, ev);

  n = d.feed(0, rDup, ev);
  OK(n == 1 && ev[0].usage == 0x07, "같은 키 두 칸은 한 번");
  d.feed(0, r0, ev);

  n = d.feed(MOD_RALT, r0, ev);
  OK(n == 1 && ev[0].usage == USAGE_RALT && (ev[0].modifiers & MOD_RALT), "오른쪽 Alt 누름");
  n = d.feed(MOD_RALT, r0, ev);
  OK(n == 0, "오른쪽 Alt 누르고 있음: 다시 안 냄");
  n = d.feed(MOD_RALT, rA, ev);
  OK(n == 1 && ev[0].usage == 0x04 && ev[0].modifiers == MOD_RALT, "Alt 누른 채 A");
  n = d.feed(0, r0, ev);
  OK(n == 0, "모두 뗌 2");

  n = d.feed(MOD_LSHIFT, rA, ev);
  OK(n == 2 && ev[0].usage == USAGE_LSHIFT && ev[1].usage == 0x04 && ev[1].modifiers == MOD_LSHIFT,
     "Shift 와 A 가 한 보고서에: Shift 먼저");
  OK(d.modifiers() == MOD_LSHIFT, "지금 수정 키");
  d.feed(0, r0, ev);
  d.reset();
  OK(d.heldKey() == 0 && d.modifiers() == 0, "reset");
}

static void testEnglish() {
  Sim s;
  OK(s.im.mode() == Mode::En, "처음은 영문");
  s.type("Hello, World! 123 (a+b)=c; \"q\" ~_~ <x> [y] {z} |\\| `a` 'b' ?/");
  EQ(s.text(), "Hello, World! 123 (a+b)=c; \"q\" ~_~ <x> [y] {z} |\\| `a` 'b' ?/", "영문 · 기호 전부");

  Sim c;
  c.tap(USAGE_CAPSLOCK);
  OK(c.im.capsLock(), "Caps Lock 켬");
  c.type("abc 1");
  c.chord(USAGE_LSHIFT, 0x04);  // Shift+a → 소문자
  c.chord(USAGE_LSHIFT, 0x1E);  // Shift+1 → ! (Caps 와 무관)
  EQ(c.text(), "ABC 1a!", "Caps Lock: 영문자만 바뀜");
  c.tap(USAGE_CAPSLOCK);
  c.type("d");
  EQ(c.text(), "ABC 1a!d", "Caps Lock 끔");
}

static void testKorean() {
  Sim s;
  s.tap(USAGE_LANG1);
  OK(s.im.mode() == Mode::Ko, "한/영 키로 한글");
  OK(s.last().modeChanged, "modeChanged");
  s.type("dkssudgktpdy");
  EQ(s.screen(), "안녕하세[요]", "조합 중 미리보기");
  s.type(" ");
  EQ(s.screen(), "안녕하세요 ", "빈칸이 확정");
  s.type("Tkd rkqt.");
  EQ(s.text(), "안녕하세요 쌍 값.", "쌍자음 · 겹받침 · 마침표");
  s.type("\n");
  EQ(s.text(), "안녕하세요 쌍 값.\n", "Enter");

  // Shift 를 누른 채 모음까지 친다(빠르게 칠 때)
  Sim h;
  h.tap(USAGE_LANG1);
  h.down(USAGE_LSHIFT);
  h.tap(0x17);  // T → ㅆ
  h.tap(0x0E);  // K → ㅏ
  h.up(USAGE_LSHIFT);
  h.tap(0x07);  // d → ㅇ
  EQ(h.screen(), "[쌍]", "Shift 누른 채 ㅆ+ㅏ");
  h.down(USAGE_LSHIFT);
  h.tap(0x12);  // O → ㅒ
  h.up(USAGE_LSHIFT);
  EQ(h.screen(), "싸[얘]", "Shift ㅒ: 받침 ㅇ 이 넘어감");

  // 한글 모드에서 Caps Lock 은 무시한다
  Sim c;
  c.tap(USAGE_CAPSLOCK);
  c.tap(USAGE_LANG1);
  c.type("rkqtdl");
  EQ(c.screen(), "값[이]", "Caps 켜도 한글은 그대로");
  c.tap(USAGE_LANG1);
  c.type("ab");
  EQ(c.text(), "값이AB", "영문으로 돌아오면 Caps 가 산다");
}

static void testToggleKeepsText() {
  Sim s;
  s.tap(USAGE_LANG1);
  s.type("gks");
  EQ(s.screen(), "[한]", "조합 중");
  s.tap(USAGE_LANG1);
  OK(!s.im.isComposing() && s.pre == 0, "전환하면 조합 확정");
  s.type("a");
  EQ(s.text(), "한a", "한/영 전환에도 글자를 잃지 않음");
  s.tap(USAGE_RALT);
  OK(s.im.mode() == Mode::Ko, "오른쪽 Alt 로 한글");
  s.type("rmf");
  s.tap(USAGE_RALT);
  s.type("b");
  EQ(s.text(), "한a글b", "오른쪽 Alt 전환");

  // 오른쪽 Alt 를 떼기 전에 다음 키를 친다(롤오버) → 글자로 들어가야 한다
  Sim r;
  r.down(USAGE_RALT);
  r.tap(0x15);  // r → ㄱ
  r.up(USAGE_RALT);
  r.type("k");
  EQ(r.screen(), "[가]", "오른쪽 Alt 롤오버");

  // 오른쪽 Alt 를 전환에 쓰지 않으면 왼쪽 Alt 처럼 단축키
  Options o;
  o.toggleRightAlt = false;
  Sim n(o);
  n.chord(USAGE_RALT, 0x04);
  OK(n.im.mode() == Mode::En && n.shortcuts == "a" && n.text().empty(), "오른쪽 Alt 끔: 단축키");

  // LANG1 끔
  Options o2;
  o2.toggleLang1 = false;
  Sim m(o2);
  m.tap(USAGE_LANG1);
  OK(m.im.mode() == Mode::En, "한/영 키 끔");
}

static void testShiftSpaceAndCapsOptions() {
  Sim d;
  d.chord(USAGE_LSHIFT, USAGE_SPACE);
  OK(d.im.mode() == Mode::En && d.text() == " ", "Shift+Space 기본은 빈칸");

  Options o;
  o.toggleShiftSpace = true;
  Sim s(o);
  s.chord(USAGE_LSHIFT, USAGE_SPACE);
  OK(s.im.mode() == Mode::Ko && s.text().empty(), "Shift+Space 켬: 전환");
  s.type("rk");
  s.chord(USAGE_RSHIFT, USAGE_SPACE);
  s.type("a");
  EQ(s.text(), "가a", "Shift+Space 로 돌아옴");

  Options o2;
  o2.toggleCapsLock = true;
  Sim c(o2);
  c.tap(USAGE_CAPSLOCK);
  OK(c.im.mode() == Mode::Ko && !c.im.capsLock(), "Caps Lock 으로 전환");
  c.type("rk");
  c.tap(USAGE_CAPSLOCK);
  c.type("a");
  EQ(c.text(), "가a", "Caps Lock 전환에도 글자 유지");
}

static void testBackspace() {
  Sim s;
  s.tap(USAGE_LANG1);
  s.type("rkfr");
  EQ(s.screen(), "[갉]", "갉");
  s.tap(USAGE_BACKSPACE);
  EQ(s.screen(), "[갈]", "지우기 1: 자모 하나");
  OK(s.last().cmd == Command::None, "조합 중 지우기는 편집기에 안 넘김");
  s.tap(USAGE_BACKSPACE);
  s.tap(USAGE_BACKSPACE);
  EQ(s.screen(), "[ㄱ]", "지우기 3");
  s.tap(USAGE_BACKSPACE);
  EQ(s.screen(), "", "지우기 4: 비움");
  OK(s.last().cmd == Command::None, "마지막 자모도 조합 안에서");

  Sim t;
  t.tap(USAGE_LANG1);
  t.type("dkssud");
  EQ(t.screen(), "안[녕]", "안녕 조합");
  for (int i = 0; i < 3; ++i) t.tap(USAGE_BACKSPACE);
  EQ(t.screen(), "안", "녕 → 녀 → ㄴ → 없음");
  t.tap(USAGE_BACKSPACE);
  OK(t.last().cmd == Command::Backspace, "확정된 글자는 편집기가 지움");
  EQ(t.screen(), "", "안 지움");
  t.tap(USAGE_BACKSPACE);
  EQ(t.screen(), "", "빈 글에서 지우기");

  Sim e;
  e.type("ab");
  e.tap(USAGE_BACKSPACE);
  EQ(e.text(), "a", "영문 지우기");
}

static void testCommandsFlush() {
  Sim s;
  s.tap(USAGE_LANG1);
  s.type("rk");
  s.tap(USAGE_LEFT);
  EQ(s.screen(), "가", "화살표가 확정");
  OK(s.cur == 0, "커서 왼쪽");
  s.type("sk");
  EQ(s.screen(), "[나]가", "앞에 끼워 넣기");
  s.tap(USAGE_RIGHT);
  EQ(s.text(), "나가", "확정 후 오른쪽");
  OK(s.cur == 2, "커서 끝");

  Sim d;
  d.tap(USAGE_LANG1);
  d.type("rk");
  d.tap(USAGE_LEFT);
  d.tap(USAGE_DELETE);
  EQ(d.text(), "", "Delete");

  Sim t;
  t.tap(USAGE_LANG1);
  t.type("rk");
  t.tap(USAGE_TAB);
  t.type("sk");
  t.tap(USAGE_ESCAPE);
  EQ(t.text(), "가\t나", "Tab · Esc 도 확정");

  // 단축키: 조합을 확정하고, 한글 모드여도 영문 글쇠로 넘긴다
  Sim k;
  k.tap(USAGE_LANG1);
  k.type("rk");
  k.chord(USAGE_LCTRL, 0x16);  // Ctrl+S
  EQ(k.text(), "가", "Ctrl+S 가 확정");
  OK(k.shortcuts == "s", "Ctrl+S 단축키");
  OK(k.last().modifiers & MOD_LCTRL, "단축키 수정 키");
  k.down(USAGE_LCTRL);
  k.down(USAGE_LSHIFT);
  k.tap(0x16);
  k.up(USAGE_LSHIFT);
  k.up(USAGE_LCTRL);
  OK(k.shortcuts == "ss", "Ctrl+Shift+S 도 소문자 글쇠");
  k.chord(USAGE_LGUI, 0x06);  // ⌘C
  k.chord(USAGE_LALT, 0x04);  // 왼쪽 Alt+A
  OK(k.shortcuts == "ssca", "GUI · 왼쪽 Alt 단축키");
  EQ(k.text(), "가", "단축키는 글자를 넣지 않음");

  // 쓰지 않는 키는 조합을 건드리지 않는다
  Sim f;
  f.tap(USAGE_LANG1);
  f.type("rk");
  f.tap(0x3A);          // F1
  f.tap(USAGE_LANG2);   // 한자
  f.tap(USAGE_LSHIFT);  // Shift 만
  EQ(f.screen(), "[가]", "F1 · 한자 · Shift 는 조합 유지");
  f.type("s");
  EQ(f.screen(), "[간]", "이어서 조합");
}

static void testFlushAndSetMode() {
  InputMethod im;
  im.setMode(Mode::Ko);
  KeyDown r = {0x15, 0}, k = {0x0E, 0};
  im.key(r);
  Output o = im.key(k);
  OK(o.preedit == 0xAC00 && o.textLen == 0, "가 조합");
  Output f = im.flush();
  OK(f.textLen == 1 && f.text[0] == 0xAC00 && f.preedit == 0, "flush 확정");
  Output f2 = im.flush();
  OK(f2.textLen == 0, "두 번째 flush 는 빈");
  im.key(r);
  Output m = im.setMode(Mode::Ko);
  OK(m.textLen == 0 && m.preedit == 0x3131 && !m.modeChanged, "같은 모드: 그대로");
  Output m2 = im.setMode(Mode::En);
  OK(m2.textLen == 1 && m2.text[0] == 0x3131 && m2.modeChanged && im.mode() == Mode::En, "모드 바꾸면 확정");
}

static void testRepeatAndLongText() {
  // 되풀이: 펌웨어는 heldKey() 를 같은 KeyDown 으로 다시 넣는다
  Sim s;
  s.type("abc");
  s.down(USAGE_BACKSPACE);
  OK(s.dec.heldKey() == USAGE_BACKSPACE, "지우기 누르고 있음");
  for (int i = 0; i < 5; ++i) {
    KeyDown again = {s.dec.heldKey(), s.dec.modifiers()};
    s.apply(s.im.key(again));
  }
  s.up(USAGE_BACKSPACE);
  EQ(s.text(), "", "지우기 되풀이(넘쳐도 안전)");

  // 긴 글: 한/영 섞은 문단
  Sim l;
  l.tap(USAGE_LANG1);
  l.type("dhsmf ghldml wkfy:");
  l.tap(USAGE_LANG1);
  l.type(" PaperDIY 4.7\" ");
  l.tap(USAGE_LANG1);
  l.type("ghkaus, wjswk=rmfTl!\n");
  l.tap(USAGE_LANG1);
  l.type("OK.");
  EQ(l.text(), "오늘 회의 자료: PaperDIY 4.7\" 화면, 전자=글씨!\nOK.", "한/영 섞은 문단");
}

int main() {
  testKeyMap();
  testDecoder();
  testEnglish();
  testKorean();
  testToggleKeepsText();
  testShiftSpaceAndCapsOptions();
  testBackspace();
  testCommandsFlush();
  testFlushAndSetMode();
  testRepeatAndLongText();
  testSameReportAndErrors();
  testReconnect();
  testCapsStateAcrossModes();
  printf("결과: %d PASS, %d FAIL\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
