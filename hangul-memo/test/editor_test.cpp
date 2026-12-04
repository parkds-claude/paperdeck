// Editor 시험: 글 고치기 · 줄 나누기 · 커서 · 화면 넘기기 · 조합 글자 · 단축키.
// 폭: 영문 · 숫자 · 기호 1, 그 밖(한글) 2, 제어 글자 0. 글 칸 폭 10.
#include "editor/Editor.h"
#include "editor/Utf8.h"
#include "input/InputMethod.h"
#include "input/KeyMap.h"
#include <cstdio>
#include <string>
#include <vector>

using editor::Editor;
using input::Command;

static int g_pass = 0, g_fail = 0;
static void ok(bool cond, const char* label, int line) {
  if (cond) { ++g_pass; } else { ++g_fail; printf("FAIL  [%s] (줄 %d)\n", label, line); }
}
#define OK(cond, label) ok((cond), (label), __LINE__)
static void eq(const std::string& got, const std::string& want, const char* label, int line) {
  if (got == want) { ++g_pass; } else { ++g_fail; printf("FAIL  [%s] (줄 %d) \"%s\"  기대=\"%s\"\n", label, line, got.c_str(), want.c_str()); }
}
#define EQ(got, want, label) eq((got), (want), (label), __LINE__)

struct TestMetrics : editor::Metrics {
  int advance(uint32_t cp) const override {
    if (cp < 0x20) return 0;
    return cp < 0x80 ? 1 : 2;
  }
};
static TestMetrics M;

// 편집 하나를 보내는 도우미
static Editor::Action type(Editor& e, const char* utf8) {
  std::vector<uint32_t> cps = editor::decodeUtf8(utf8);
  Editor::Action a = Editor::Action::None;
  for (size_t i = 0; i < cps.size(); ++i) a = e.apply(&cps[i], 1, 0, 0, 0, 0);
  return a;
}
static Editor::Action cmd(Editor& e, Command c, uint8_t mods = 0) {
  return e.apply(nullptr, 0, (uint8_t)c, 0, mods, 0);
}
static Editor::Action shortcut(Editor& e, char ch, uint8_t mods) {
  return e.apply(nullptr, 0, (uint8_t)Command::Shortcut, ch, mods, 0);
}
static Editor::Action pre(Editor& e, uint32_t cp) { return e.apply(nullptr, 0, 0, 0, 0, cp); }

// 화면 전체: 줄마다 '|' 로 잇고, 커서 자리에 '^', 조합 글자는 [ ] 로
static std::string screen(const Editor& e) {
  std::string s;
  for (int r = 0; r < e.rows(); ++r) {
    Editor::Row row = e.row(r);
    if (r) s += "|";
    for (int i = 0; i <= (int)row.cps.size(); ++i) {
      if (i == row.cursorCol) s += "^";
      if (i == (int)row.cps.size()) break;
      std::vector<uint32_t> one(1, row.cps[(size_t)i]);
      if (i == row.preeditCol) s += "[" + editor::encodeUtf8(one) + "]";
      else s += editor::encodeUtf8(one);
    }
  }
  return s;
}

static void testBasics() {
  Editor e(M, 10, 3);
  EQ(screen(e), "^||", "빈 글");
  OK(e.lineCount() == 1 && e.cursorLine() == 0, "빈 글 한 줄");
  type(e, "hello");
  EQ(screen(e), "hello^||", "영문");
  OK(e.modified() && e.length() == 5 && e.cursor() == 5, "길이 · 커서");
  cmd(e, Command::Backspace);
  EQ(e.utf8(), "hell", "지우기");
  cmd(e, Command::Left);
  cmd(e, Command::Left);
  EQ(screen(e), "he^ll||", "왼쪽");
  cmd(e, Command::Delete);
  EQ(e.utf8(), "hel", "Delete");
  cmd(e, Command::Home);
  EQ(screen(e), "^hel||", "Home");
  cmd(e, Command::Backspace);
  EQ(e.utf8(), "hel", "맨 앞에서 지우기");
  cmd(e, Command::End);
  cmd(e, Command::Delete);
  EQ(screen(e), "hel^||", "맨 끝에서 Delete");
  cmd(e, Command::Right);
  OK(e.cursor() == 3, "끝에서 오른쪽");
  cmd(e, Command::Enter);
  type(e, "x");
  EQ(screen(e), "hel|x^|", "줄바꿈");
  cmd(e, Command::Tab);
  EQ(e.utf8(), "hel\nx", "첫 항목에서 Tab 은 아무것도(위에 항목이 없다)");
  cmd(e, Command::Escape);
  EQ(e.utf8(), "hel\nx", "Esc 는 아무것도");
}

static void testWrap() {
  Editor e(M, 10, 4);
  type(e, "aaaa bbbb cccc");
  EQ(screen(e), "aaaa bbbb |cccc^||", "빈칸에서 끊기");
  OK(e.lineCount() == 2, "두 줄");

  Editor l(M, 10, 3);
  type(l, "abcdefghijklmno");
  EQ(screen(l), "abcdefghij|klmno^|", "긴 낱말은 글자로 끊기");

  Editor k(M, 10, 3);
  type(k, "가나다라마바");
  EQ(screen(k), "가나다라마|바^|", "한글 폭 2");
  Editor k2(M, 10, 3);
  type(k2, "가나다 라마바사");
  EQ(screen(k2), "가나다 |라마바사^|", "한글도 빈칸에서 끊기");

  Editor s(M, 10, 3);
  type(s, "aaaaaaaaaa     b");
  EQ(screen(s), "aaaaaaaaaa     |b^|", "빈칸은 줄 끝에 매달린다");

  Editor n(M, 10, 3);
  type(n, "ab\n");
  EQ(screen(n), "ab|^|", "끝 줄바꿈 뒤 빈 줄");
  type(n, "\n\n");
  OK(n.lineCount() == 4 && n.cursorLine() == 3, "빈 줄 여러 개");

  Editor w(M, 10, 3);
  type(w, "aaaaaaaaa가");
  EQ(screen(w), "aaaaaaaaa|가^|", "넓은 글자가 넘치면 다음 줄");
}

static void testVertical() {
  Editor e(M, 10, 5);
  type(e, "abcdef\nab\nabcdef");
  cmd(e, Command::Up);
  EQ(screen(e), "abcdef|ab^|abcdef||", "위: 짧은 줄 끝");
  cmd(e, Command::Up);
  EQ(screen(e), "abcdef^|ab|abcdef||", "위: 가로 자리 지킴");
  cmd(e, Command::Up);
  OK(e.cursor() == 0, "맨 위에서 위 → 맨 앞");
  cmd(e, Command::Down);
  EQ(screen(e), "abcdef|^ab|abcdef||", "아래");
  cmd(e, Command::Right);
  cmd(e, Command::Down);
  EQ(screen(e), "abcdef|ab|a^bcdef||", "아래 2");
  cmd(e, Command::Down);
  OK(e.cursor() == e.length(), "맨 아래에서 아래 → 맨 끝");

  // 한글 폭: 가로 자리는 점으로 지킨다
  Editor k(M, 10, 3);
  type(k, "가나다\nabcdef");
  cmd(k, Command::Left);
  cmd(k, Command::Left);  // abcd^ef  (x=4)
  cmd(k, Command::Up);
  EQ(screen(k), "가나^다|abcdef|", "위: x=4 → 가나 뒤");
  cmd(k, Command::Down);
  EQ(screen(k), "가나다|abcd^ef|", "아래: 원래 자리");

  // 끊긴 줄: End 는 그 줄 끝에 붙는다
  Editor w(M, 10, 3);
  type(w, "aaaa bbbb cccc");
  cmd(w, Command::Up);
  OK(w.cursorLine() == 0, "끊긴 줄로 위");
  cmd(w, Command::End);
  EQ(screen(w), "aaaa bbbb ^|cccc|", "End: 끊긴 줄 끝");
  type(w, "x");
  EQ(w.utf8(), "aaaa bbbb xcccc", "끝에 넣기");
  cmd(w, Command::Home);
  OK(w.cursorLine() == w.cursorLine() && w.row(w.cursorLine() - w.top()).cursorCol == 0, "Home");
}

static void testScroll() {
  Editor e(M, 10, 3);
  for (int i = 0; i < 10; ++i) {
    char buf[4] = {(char)('0' + i), 0, 0, 0};
    type(e, buf);
    if (i < 9) cmd(e, Command::Enter);
  }
  OK(e.lineCount() == 10 && e.top() == 7, "끝이 보이게 넘김");
  EQ(screen(e), "7|8|9^", "마지막 세 줄");
  cmd(e, Command::PageUp);
  OK(e.cursorLine() == 7 && e.top() == 7, "PageUp 은 두 줄(보이는 줄 - 1)");
  cmd(e, Command::PageUp);
  OK(e.cursorLine() == 5 && e.top() == 5, "PageUp 2");
  cmd(e, Command::Home, input::MOD_LCTRL);
  OK(e.cursor() == 0 && e.top() == 0, "Ctrl+Home");
  cmd(e, Command::PageDown);
  OK(e.cursorLine() == 2 && e.top() == 0, "PageDown");
  cmd(e, Command::End, input::MOD_LCTRL);
  OK(e.cursor() == e.length() && e.top() == 7, "Ctrl+End");
  // 글이 줄면 위쪽도 당긴다
  for (int i = 0; i < 30; ++i) cmd(e, Command::Backspace);
  OK(e.length() == 0 && e.top() == 0 && e.lineCount() == 1, "다 지우면 맨 위");
}

static void testPreedit() {
  Editor e(M, 10, 3);
  type(e, "ab");
  pre(e, 0xAC00);
  EQ(screen(e), "ab[가]||", "조합 글자는 커서 자리");
  OK(e.length() == 2, "조합 글자는 글에 없음");
  e.apply(nullptr, 0, 0, 0, 0, 0);
  cmd(e, Command::Left);
  pre(e, 0xAC01);
  EQ(screen(e), "a[각]b||", "가운데 조합");
  uint32_t ga = 0xAC00;
  e.apply(&ga, 1, 0, 0, 0, 0);
  EQ(screen(e), "a가^b||", "확정");

  Editor w(M, 10, 3);
  type(w, "aaaaaaaaa");
  pre(w, 0xAC00);
  EQ(screen(w), "aaaaaaaaa|[가]|", "조합 글자도 줄을 넘긴다");
  uint32_t ga2 = 0xAC00;
  w.apply(&ga2, 1, (uint8_t)Command::Enter, 0, 0, 0);
  EQ(screen(w), "aaaaaaaaa|가|^", "글자 넣고 줄바꿈(한 편집)");
}

static void testShortcuts() {
  const uint8_t CTRL = input::MOD_LCTRL, GUI = input::MOD_LGUI, ALT = input::MOD_LALT;
  Editor e(M, 10, 3);
  type(e, "ab");
  OK(shortcut(e, 's', CTRL) == Editor::Action::Save, "Ctrl+S 저장");
  OK(shortcut(e, 's', GUI) == Editor::Action::Save, "⌘S 저장");
  OK(shortcut(e, 'n', CTRL) == Editor::Action::NewFile, "Ctrl+N 새 파일");
  OK(shortcut(e, '1', CTRL) == Editor::Action::InsertDate, "Ctrl+1 날짜 넣기");
  OK(shortcut(e, '1', 0) == Editor::Action::None, "Ctrl 없는 1 은 아무 일도 없다");
  {
    Editor t(M, 10, 5);
    OK(t.title().empty(), "빈 메모의 제목은 빈 글");
    t.load("회의록 12월\n안건\n\t예산");
    OK(t.title() == "회의록 12월", "제목은 첫 문단 전체");
    // 화면 맨 위 줄은 앞 몇십 자만 그린다. 첫 문단이 긴 메모(줄바꿈 없는 8천 자)에서 통째로 복사하지 않게
    OK(t.title(3) == "회의록", "앞 세 글자");
    OK(t.title(100) == "회의록 12월", "한도가 넉넉하면 전체");
    OK(t.title(0).empty(), "한도 0");
  }
  OK(cmd(e, Command::PageDown, CTRL) == Editor::Action::NextFile, "Ctrl+PageDown 다음 파일");
  OK(cmd(e, Command::PageUp, CTRL) == Editor::Action::PrevFile, "Ctrl+PageUp 앞 파일");
  OK(shortcut(e, 's', ALT) == Editor::Action::None, "Alt+S 는 아무것도");
  OK(shortcut(e, 'x', CTRL) == Editor::Action::None, "모르는 단축키");
  EQ(e.utf8(), "ab", "단축키는 글을 바꾸지 않음");
  // 글자와 단축키가 한 편집에 오면 글자를 먼저 넣는다
  uint32_t ga = 0xAC00;
  OK(e.apply(&ga, 1, (uint8_t)Command::Shortcut, 's', CTRL, 0) == Editor::Action::Save, "확정 + 저장");
  EQ(e.utf8(), "ab가", "확정된 글자가 들어감");
}

static void testLoadSaveLimit() {
  Editor e(M, 10, 3);
  e.load("첫 줄\n둘째 줄");
  OK(!e.modified() && e.cursor() == e.length(), "불러오면 끝으로, 고침 없음");
  EQ(e.utf8(), "첫 줄\n둘째 줄", "그대로 저장");
  type(e, "!");
  OK(e.modified(), "고침");
  e.markSaved();
  OK(!e.modified(), "저장 표시");
  e.load("a\r\nb\rc\td");
  EQ(e.utf8(), "a\nb\nc    d", "CR · 탭 정리");

  // 한도보다 긴 파일은 잘렸다고 알린다(그대로 저장하면 뒤가 사라진다)
  Editor big(M, 10, 3, 5);
  OK(!big.load("abcdefgh"), "잘림 알림");
  EQ(big.utf8(), "abcde", "앞부분만");
  OK(big.load("abc"), "한도 안은 그대로");

  Editor s(M, 10, 3, 5);
  type(s, "abcdefg");
  EQ(s.utf8(), "abcde", "길이 한도");
  OK(s.full(), "가득");
  cmd(s, Command::Enter);
  cmd(s, Command::Tab);
  EQ(s.utf8(), "abcde", "가득 차면 줄바꿈 · 탭도 안 들어감");
  cmd(s, Command::Backspace);
  type(s, "z");
  EQ(s.utf8(), "abcdz", "지우면 다시 들어감");
  // 제어 글자는 넣지 않는다
  Editor c(M, 10, 3);
  uint32_t bad[3] = {'a', 0x07, 'b'};
  c.apply(bad, 3, 0, 0, 0, 0);
  EQ(c.utf8(), "ab", "제어 글자 버림");
}

// ── 다이널리스트처럼 쓰기(2026-12-03): 문단 앞 탭 = 단계, 첫 문단 = 제목 ──
static const uint8_t SHIFT = input::MOD_LSHIFT;
static const uint8_t CTRL_SHIFT = input::MOD_LCTRL | input::MOD_LSHIFT;

// 줄마다 "들여쓰기 수" + ("*" 글머리표) + 글. 줄은 '|' 로 잇는다. 글이 없는 화면 줄은 뺀다.
static std::string outline(const Editor& e) {
  std::string s;
  for (int r = 0; r < e.rows(); ++r) {
    if (e.top() + r >= e.lineCount()) break;
    Editor::Row row = e.row(r);
    if (r) s += "|";
    s += std::to_string(row.indent);
    if (row.bullet) s += "*";
    for (int i = 0; i <= (int)row.cps.size(); ++i) {
      if (i == row.cursorCol) s += "^";
      if (i == (int)row.cps.size()) break;
      std::vector<uint32_t> one(1, row.cps[(size_t)i]);
      if (i == row.preeditCol) s += "[" + editor::encodeUtf8(one) + "]";
      else s += editor::encodeUtf8(one);
    }
  }
  return s;
}

// 글을 읽고 커서를 n 번째 문단(0 = 제목)의 글 맨 앞에 둔다
static void at(Editor& e, const char* text, int para) {
  e.load(text);
  cmd(e, Command::Home, input::MOD_LCTRL);
  for (int i = 0; i < para; ++i) {
    cmd(e, Command::End);
    cmd(e, Command::Right);
  }
}

static void testOutlineLayout() {
  Editor e(M, 20, 8, 500000, Editor::Indent(2, 2));
  e.load("T\na\n\tb\n\t\tc\nd");
  EQ(e.utf8(), "T\na\n\tb\n\t\tc\nd", "탭은 그대로 저장");
  EQ(outline(e), "0T|2*a|4*b|6*c|2*d^", "제목은 글머리표 없음, 항목은 단계만큼 들여쓰기");

  Editor w(M, 10, 6, 500000, Editor::Indent(2, 2));
  w.load("T\n\tabcdefgh");
  EQ(outline(w), "0T|4*abcdef|4gh^", "접힌 줄은 글 첫머리에 맞춘다");
  Editor w2(M, 10, 6, 500000, Editor::Indent(2, 2));
  w2.load("T\naaa bbb ccc");
  EQ(outline(w2), "0T|2*aaa bbb |2ccc^", "항목도 빈칸에서 끊는다");

  Editor l(M, 20, 6, 500000, Editor::Indent(2, 2));
  l.load("\tT\na\tb\n\t\t\t\t\t\t\t\t\t\tx");
  EQ(l.utf8(), "    T\na    b\n\t\t\t\t\t\t\t\t        x", "제목 탭 · 글 중간 탭 · 8개 넘는 탭은 빈칸 4개");

  uint32_t tab = '\t';
  Editor t(M, 20, 6, 500000, Editor::Indent(2, 2));
  type(t, "T\na");
  t.apply(&tab, 1, 0, 0, 0, 0);
  EQ(t.utf8(), "T\na", "탭 글자는 글로 넣지 않는다");

  Editor sg(M, 20, 6, 500000, Editor::Indent(2, 2));
  at(sg, "T\na\nb", 2);
  uint32_t before = sg.rowSignature(2);
  cmd(sg, Command::Tab);
  OK(sg.rowSignature(2) != before, "단계가 바뀌면 줄 서명이 바뀐다");
}

static void testOutlineIndent() {
  Editor e(M, 20, 8, 500000, Editor::Indent(2, 2));
  at(e, "T\na\nb", 2);
  cmd(e, Command::Tab);
  EQ(e.utf8(), "T\na\n\tb", "Tab: 한 단계 안으로");
  EQ(outline(e), "0T|2*a|4*^b", "커서는 글 맨 앞 그대로");
  OK(e.modified(), "고침");
  cmd(e, Command::Tab);
  EQ(e.utf8(), "T\na\n\tb", "위 항목보다 두 단계 깊어지지 않는다");
  cmd(e, Command::Tab, SHIFT);
  EQ(e.utf8(), "T\na\nb", "Shift+Tab: 한 단계 밖으로");
  cmd(e, Command::Tab, SHIFT);
  EQ(e.utf8(), "T\na\nb", "첫 단계에서 Shift+Tab 은 아무것도");

  at(e, "T\na\nb", 0);
  cmd(e, Command::Tab);
  cmd(e, Command::Tab, SHIFT);
  EQ(e.utf8(), "T\na\nb", "제목에서는 아무것도");
  OK(!e.modified(), "아무것도 안 했으면 고침 아님");
  at(e, "T\na\nb", 1);
  cmd(e, Command::Tab);
  EQ(e.utf8(), "T\na\nb", "첫 항목은 못 들어간다");

  at(e, "T\na\nb\n\tc\nd", 2);
  cmd(e, Command::Tab);
  EQ(e.utf8(), "T\na\n\tb\n\t\tc\nd", "Tab: 딸린 항목도 함께");
  cmd(e, Command::Tab, SHIFT);
  EQ(e.utf8(), "T\na\nb\n\tc\nd", "Shift+Tab: 딸린 항목도 함께");

  // 밖으로 뺀 항목은 원래 부모의 남은 자식 뒤로 간다
  at(e, "T\na\n\tb\n\t\tc\n\td\ne", 2);
  cmd(e, Command::Tab, SHIFT);
  EQ(e.utf8(), "T\na\n\td\nb\n\tc\ne", "남은 자식(d)은 부모(a)에 남는다");
  EQ(outline(e), "0T|2*a|4*d|2*^b|4*c|2*e", "커서는 옮긴 항목을 따라간다");
  // 글 끝 항목(끝에 줄바꿈 없음)도 옮겨진다
  at(e, "T\na\n\tb\n\tc", 2);
  cmd(e, Command::Tab, SHIFT);
  EQ(e.utf8(), "T\na\n\tc\nb", "끝 문단과 자리 바꿈");

  // 가장 깊은 단계 8
  at(e, "T\na\n\tb\n\t\tc\n\t\t\td\n\t\t\t\te\n\t\t\t\t\tf\n\t\t\t\t\t\tg\n\t\t\t\t\t\t\th\n\t\t\t\t\t\t\t\ti\n\t\t\t\t\t\t\t\tj", 10);
  cmd(e, Command::Tab);
  OK(e.utf8().find("\t\t\t\t\t\t\t\t\tj") == std::string::npos, "단계 8 을 넘지 않는다");

  // 한도: 탭이 들어갈 자리가 없으면 하지 않는다
  Editor f(M, 20, 6, 5, Editor::Indent(2, 2));
  at(f, "T\na\nb", 2);
  cmd(f, Command::Tab);
  EQ(f.utf8(), "T\na\nb", "가득 차면 Tab 도 안 된다");
}

static void testOutlineEnterMerge() {
  Editor e(M, 20, 8, 500000, Editor::Indent(2, 2));
  type(e, "T");
  cmd(e, Command::Enter);
  type(e, "a");
  EQ(outline(e), "0T|2*a^", "제목에서 Enter: 첫 단계 항목");

  at(e, "T\n\tab", 1);  // 깨진 단계(첫 항목이 단계 1)도 그대로 다룬다
  cmd(e, Command::Right);
  cmd(e, Command::Enter);
  EQ(e.utf8(), "T\n\ta\n\tb", "Enter: 같은 단계, 뒤 글은 새 항목으로");
  EQ(outline(e), "0T|4*a|4*^b", "커서는 새 항목 글 맨 앞");

  at(e, "T\na\n\tb", 1);
  cmd(e, Command::End);
  cmd(e, Command::Enter);
  type(e, "x");
  EQ(e.utf8(), "T\na\n\tx\n\tb", "자식이 있는 항목 끝에서 Enter: 첫 자식");

  at(e, "T\na\n\tb", 2);
  cmd(e, Command::Backspace);
  EQ(e.utf8(), "T\nab", "글 맨 앞 Backspace: 위 문단에 붙는다");
  EQ(outline(e), "0T|2*a^b", "커서는 붙은 자리");
  at(e, "T\na\n\tb", 1);
  cmd(e, Command::Backspace);
  EQ(e.utf8(), "Ta\n\tb", "첫 항목은 제목에 붙는다");
  at(e, "T\na\n\tb", 0);
  cmd(e, Command::Backspace);
  EQ(e.utf8(), "T\na\n\tb", "제목 맨 앞 Backspace 는 아무것도");

  at(e, "T\na\n\tb", 1);
  cmd(e, Command::End);
  cmd(e, Command::Delete);
  EQ(e.utf8(), "T\nab", "문단 끝 Delete: 아래 문단을 붙인다(탭은 뺀다)");

  // 한도: 줄바꿈과 탭이 다 들어갈 자리가 있어야 한다
  Editor f(M, 20, 6, 6, Editor::Indent(2, 2));
  at(f, "T\n\tab", 1);
  cmd(f, Command::Right);
  cmd(f, Command::Enter);
  EQ(f.utf8(), "T\n\tab", "가득 차면 Enter 도 안 된다(탭만 남지 않는다)");
}

static void testOutlineCursor() {
  Editor e(M, 20, 8, 500000, Editor::Indent(2, 2));
  at(e, "T\na\n\t\tbc", 2);
  EQ(outline(e), "0T|2*a|6*^bc", "글 맨 앞");
  cmd(e, Command::Left);
  EQ(outline(e), "0T|2*a^|6*bc", "왼쪽: 탭을 건너 위 문단 끝으로");
  cmd(e, Command::Right);
  EQ(outline(e), "0T|2*a|6*^bc", "오른쪽: 탭을 건너 글 맨 앞으로");
  cmd(e, Command::End);
  cmd(e, Command::Home);
  EQ(outline(e), "0T|2*a|6*^bc", "Home: 글 맨 앞(탭 뒤)");
  cmd(e, Command::Right);
  cmd(e, Command::Backspace);
  EQ(e.utf8(), "T\na\n\t\tc", "글 안 Backspace 는 글자만");
  pre(e, 0xAC00);
  EQ(outline(e), "0T|2*a|6*[가]c", "조합 글자도 들여쓰기 뒤에");
  pre(e, 0);

  // 위 · 아래는 화면의 가로 자리를 지킨다(들여쓰기 포함)
  at(e, "abcdefgh\n\t\tbcdef", 1);
  cmd(e, Command::Right);  // 화면 x = 6 + 1 = 7
  cmd(e, Command::Up);
  EQ(outline(e), "0abcdefg^h|6*bcdef", "위: 같은 가로 자리(7)");
  cmd(e, Command::Down);
  EQ(outline(e), "0abcdefgh|6*b^cdef", "아래: 돌아옴");
  cmd(e, Command::Home, input::MOD_LCTRL);
  cmd(e, Command::Right);  // x = 1
  cmd(e, Command::Down);
  EQ(outline(e), "0abcdefgh|6*^bcdef", "들여쓰기보다 왼쪽이면 글 맨 앞");
}

static void testOutlineMove() {
  Editor e(M, 20, 8, 500000, Editor::Indent(2, 2));
  at(e, "T\na\n\tx\nb", 3);
  cmd(e, Command::Up, CTRL_SHIFT);
  EQ(e.utf8(), "T\nb\na\n\tx", "위로: 앞 항목(딸린 것 포함)과 바꾼다");
  EQ(outline(e), "0T|2*^b|2*a|4*x", "커서는 옮긴 항목에");
  cmd(e, Command::Up, CTRL_SHIFT);
  EQ(e.utf8(), "T\nb\na\n\tx", "첫 항목은 더 못 올라간다(제목 위로 안 간다)");
  cmd(e, Command::Down, CTRL_SHIFT);
  EQ(e.utf8(), "T\na\n\tx\nb", "아래로: 뒤 항목과 바꾼다");
  cmd(e, Command::Down, CTRL_SHIFT);
  EQ(e.utf8(), "T\na\n\tx\nb", "끝 항목은 더 못 내려간다");

  at(e, "T\na\n\tx\n\ty\nb", 2);
  cmd(e, Command::Up, CTRL_SHIFT);
  EQ(e.utf8(), "T\na\n\tx\n\ty\nb", "첫 자식은 부모 밖으로 못 올라간다");
  cmd(e, Command::Down, CTRL_SHIFT);
  EQ(e.utf8(), "T\na\n\ty\n\tx\nb", "자식끼리 바꾼다");
  cmd(e, Command::Down, CTRL_SHIFT);
  EQ(e.utf8(), "T\na\n\ty\n\tx\nb", "끝 자식은 부모 밖으로 못 내려간다");

  at(e, "T\na", 0);
  cmd(e, Command::Down, CTRL_SHIFT);
  EQ(e.utf8(), "T\na", "제목은 못 옮긴다");
  OK(!e.modified(), "못 옮겼으면 고침 아님");
  // Ctrl 만 누른 위 · 아래는 지금처럼 커서만 옮긴다
  at(e, "T\na\nb", 2);
  cmd(e, Command::Up, input::MOD_LCTRL);
  EQ(e.utf8(), "T\na\nb", "Ctrl+위는 옮기기가 아니다");
}

static void testSignature() {
  Editor e(M, 10, 3);
  type(e, "ab\ncd");
  uint32_t s0 = e.rowSignature(0), s1 = e.rowSignature(1), s2 = e.rowSignature(2);
  type(e, "e");
  OK(e.rowSignature(0) == s0, "고치지 않은 줄은 그대로");
  OK(e.rowSignature(1) != s1, "고친 줄은 바뀜");
  OK(e.rowSignature(2) == s2, "빈 줄 그대로");
  cmd(e, Command::Up);
  OK(e.rowSignature(0) != s0, "커서가 오면 바뀜");
  pre(e, 0xAC00);
  uint32_t p = e.rowSignature(0);
  pre(e, 0xAC01);
  OK(e.rowSignature(0) != p, "조합 글자가 바뀌면 바뀜");
  OK(e.rowSignature(-1) == 0 && e.rowSignature(3) == 0, "화면 밖");
}

// 파일 바이트 → 글: 머리표(BOM) · 깨진 바이트 · 한도 가장자리의 CR.
// load 가 해독을 통째로 하지 않고 한 글자씩 하게 바꿔도(2026-12-03, X4 메모리) 결과가 같아야 한다.
static void testLoadBytes() {
  Editor e(M, 10, 3);
  e.load("\xEF\xBB\xBF가");
  EQ(e.utf8(), "가", "BOM 은 버린다");
  OK(e.length() == 1, "BOM 뒤 한 글자");
  e.load("a\xFF" "b");
  EQ(e.utf8(), "a\xEF\xBF\xBD" "b", "깨진 바이트는 U+FFFD");
  e.load("a\xEA\xB0");
  EQ(e.utf8(), "a\xEF\xBF\xBD\xEF\xBF\xBD", "끝에서 잘린 글자");
  e.load("a\r");
  EQ(e.utf8(), "a\n", "끝의 CR 은 줄바꿈");

  Editor lim(M, 10, 3, 5);
  OK(lim.load("abcd\r\n"), "CRLF 는 한 글자로 센다");
  EQ(lim.utf8(), "abcd\n", "CRLF 한도 안");
  OK(!lim.load("abcde\r"), "한도 뒤에 남은 CR 도 잘림이다");
  EQ(lim.utf8(), "abcde", "한도까지");
  OK(lim.load("abcde"), "딱 한도면 잘림 아님");
  OK(!lim.load("가나다라마바"), "한글도 글자로 센다");
  EQ(lim.utf8(), "가나다라마", "한글 다섯");
}

// 한 글자씩 읽는 해독기는 통째 해독(decodeUtf8)과 같은 글자를 낸다.
static void testUtf8Reader() {
  const char* samples[] = {"", "abc", "\xEF\xBB\xBF가나", ("a\xFF" "b"), "a\xEA\xB0", "x\xED\xA0\x80y",
                           "\xF0\x9F\x98\x80z", "\xC0\xAF", "줄\r\n다음"};
  for (const char* s : samples) {
    const std::string text = s;
    std::vector<uint32_t> want = editor::decodeUtf8(text);
    std::vector<uint32_t> got;
    editor::Utf8Reader r(text);
    while (!r.done()) got.push_back(r.next());
    OK(got == want, s);
  }
  std::string crlf = "a\r\nb";
  editor::Utf8Reader r(crlf);
  OK(r.next() == 'a' && r.next() == '\r', "앞 두 글자");
  OK(r.peekByte() == '\n', "다음 바이트 보기");
  OK(r.next() == '\n' && r.next() == 'b' && r.done(), "끝");
  OK(r.peekByte() == -1, "끝에서 보기");
}

// Ctrl+A(⌘A): 글 전체를 고른다. 고른 채 Backspace · Delete 는 모두 지운다.
// 다른 키(글자 · 조합 글자 · 화살표)는 고르기만 풀고 제 일을 한다(실수로 다 지우지 않게).
static void testSelectAll() {
  const uint8_t CTRL = input::MOD_LCTRL, GUI = input::MOD_LGUI;
  Editor e(M, 10, 3);
  type(e, "ab\ncd");
  OK(!e.allSelected(), "처음엔 고르지 않음");
  OK(shortcut(e, 'a', CTRL) == Editor::Action::None, "Ctrl+A 는 파일 일이 아니다");
  OK(e.allSelected(), "Ctrl+A 로 전체 고름");
  OK(e.row(0).selected && e.row(1).selected, "글 줄은 고른 줄로 그린다");
  OK(!e.row(2).selected, "글 밖의 빈 줄은 고른 줄이 아니다");
  EQ(e.utf8(), "ab\ncd", "고르기만으로는 글이 그대로");
  cmd(e, Command::Backspace);
  EQ(e.utf8(), "", "고른 채 Backspace 는 모두 지움");
  OK(!e.allSelected(), "지운 뒤 고르기 풀림");
  OK(e.modified(), "지우면 고침 표시");
  EQ(screen(e), "^||", "빈 화면, 커서는 맨 앞");

  type(e, "xy");
  shortcut(e, 'a', GUI);
  OK(e.allSelected(), "⌘A 도 고른다");
  cmd(e, Command::Delete);
  EQ(e.utf8(), "", "고른 채 Delete 도 모두 지움");

  type(e, "pq");
  shortcut(e, 'a', CTRL);
  cmd(e, Command::Left);
  OK(!e.allSelected(), "화살표는 고르기를 푼다");
  EQ(e.utf8(), "pq", "화살표는 글을 지우지 않는다");
  cmd(e, Command::Backspace);
  EQ(e.utf8(), "q", "풀린 뒤 Backspace 는 한 글자");
  shortcut(e, 'a', CTRL);
  type(e, "z");
  OK(!e.allSelected(), "글자를 치면 고르기를 푼다");
  EQ(e.utf8(), "zq", "친 글자는 커서 자리에 들어간다");
  shortcut(e, 'a', CTRL);
  pre(e, 0xAC00);
  OK(!e.allSelected(), "조합 글자도 고르기를 푼다");
  e.apply(nullptr, 0, 0, 0, 0, 0);
  EQ(e.utf8(), "zq", "조합만 하다 지운 글은 그대로");
  shortcut(e, 'a', CTRL);
  shortcut(e, 's', CTRL);
  OK(!e.allSelected(), "다른 단축키도 고르기를 푼다");

  Editor b(M, 10, 3);
  shortcut(b, 'a', CTRL);
  OK(!b.allSelected(), "빈 메모는 고를 것이 없다");

  // 조합 중에 Ctrl+A: Stick 이 확정 글자를 같은 편집에 싣는다. 그 글자까지 고른다
  Editor c(M, 10, 3);
  type(c, "ab");
  uint32_t ga = 0xAC00;
  c.apply(&ga, 1, (uint8_t)Command::Shortcut, 'a', CTRL, 0);
  OK(c.allSelected(), "확정 글자와 함께 온 Ctrl+A");
  cmd(c, Command::Backspace);
  EQ(c.utf8(), "", "확정 글자까지 지움");

  Editor s(M, 10, 3);
  type(s, "ab");
  const uint32_t s0 = s.rowSignature(0);
  shortcut(s, 'a', CTRL);
  OK(s.rowSignature(0) != s0, "고르면 줄 서명이 바뀐다");
  cmd(s, Command::End);
  OK(s.rowSignature(0) == s0, "풀면 서명이 돌아온다");
  shortcut(s, 'a', CTRL);
  s.load("new");
  OK(!s.allSelected(), "다른 메모를 읽으면 풀림");

  Editor l(M, 10, 2);
  type(l, "1\n2\n3\n4");
  shortcut(l, 'a', CTRL);
  OK(l.row(0).selected && l.row(1).selected, "넘긴 화면의 줄도 고른 줄");
}

int main() {
  testBasics();
  testLoadBytes();
  testUtf8Reader();
  testWrap();
  testVertical();
  testScroll();
  testPreedit();
  testShortcuts();
  testLoadSaveLimit();
  testOutlineLayout();
  testOutlineIndent();
  testOutlineEnterMerge();
  testOutlineCursor();
  testOutlineMove();
  testSignature();
  testSelectAll();
  printf("결과: %d PASS, %d FAIL\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
