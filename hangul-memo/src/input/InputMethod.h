#pragma once
//
// InputMethod — 눌린 키를 받아 편집기가 할 일을 알려 준다. 한/영 두 모드.
//
// 편집기는 Output 을 받아 이 차례로 처리한다.
//   1. text[0..textLen) 를 커서 자리에 넣는다(넣은 만큼 커서가 오른쪽으로 간다).
//   2. cmd 를 한다(지우기 · 줄바꿈 · 커서 이동 · 단축키).
//   3. preedit(조합 중인 글자)를 커서 자리에 덧그린다. 이 글자는 아직 글에 넣지 않는다.
//
// 규칙
//   - 한/영 전환: LANG1(한/영 키), 오른쪽 Alt. 옵션으로 Shift+Space, Caps Lock.
//   - Caps Lock: 영문 모드에서만 영문자를 대문자로 바꾼다. 한글 조합에는 쓰지 않는다
//     (켜져 있어도 쌍자음은 Shift 로만). 상태는 어느 모드에서 눌러도 바뀐다(실제 키보드와 같다).
//     키보드에 불이 없으니 펌웨어가 capsLock() 을 화면에 보인다.
//   - 한/영 전환 키는 다른 수정 키와 함께 눌러도 전환한다(Shift+Space 만 Ctrl · Alt · GUI 를 본다).
//   - Ctrl · GUI(⌘ · 윈도 키) · 왼쪽 Alt 를 누른 글쇠는 글자가 아니라 단축키다.
//   - 조합 중에 글자가 아닌 키(빈칸 · 기호 · Enter · 화살표 · 단축키 · 한/영)를 치면
//     조합 글자를 먼저 확정한다. 글자를 잃지 않는다.
//   - 조합 중 Backspace 는 자모 하나를 되돌린다. 조합이 없으면 편집기가 한 글자 지운다.
//
#include <cstdint>
#include "hangul/HangulAutomaton.h"
#include "input/ReportDecoder.h"

namespace input {

enum class Mode : uint8_t { En, Ko };

enum class Command : uint8_t {
  None,
  Backspace,  // 커서 앞 한 글자 지우기
  Delete,     // 커서 뒤 한 글자 지우기
  Enter,      // 줄바꿈
  Tab,
  Escape,
  Left,
  Right,
  Up,
  Down,
  Home,
  End,
  PageUp,
  PageDown,
  Shortcut,   // shortcut 글쇠와 modifiers 로 편집기가 정한다(예: Ctrl+S 저장)
};

struct Options {
  bool toggleLang1;       // 한/영 키(HID LANG1)로 전환. 기본 켬
  bool toggleRightAlt;    // 오른쪽 Alt 로 전환. 기본 켬
  bool toggleShiftSpace;  // Shift+Space 로 전환. 기본 끔(영문 대문자 뒤 빈칸과 헷갈린다)
  bool toggleCapsLock;    // Caps Lock 으로 전환(macOS 방식). 기본 끔
  Options()
      : toggleLang1(true), toggleRightAlt(true), toggleShiftSpace(false), toggleCapsLock(false) {}
};

struct Output {
  static const int MAX_TEXT = 4;
  uint32_t text[MAX_TEXT];  // 커서 자리에 넣을 글자(유니코드), 차례대로
  int textLen;
  uint32_t preedit;   // 조합 중인 글자. 0 = 없음
  Command cmd;
  char shortcut;      // cmd == Shortcut 일 때 글쇠(Shift 를 뺀 US 배열 글자)
  uint8_t modifiers;  // cmd 에 딸린 수정 키
  bool modeChanged;   // 이 키로 한/영이 바뀌었다
  Output() : text(), textLen(0), preedit(0), cmd(Command::None), shortcut(0), modifiers(0),
             modeChanged(false) {}
};

class InputMethod {
 public:
  explicit InputMethod(const Options& opt = Options());

  Output key(const KeyDown& k);

  // 조합 중인 글자를 확정한다(저장 · 잠자기 · 파일 바꾸기 전에 부른다).
  Output flush();

  // 모드를 정한다. 바뀌면 조합 글자를 먼저 확정한다.
  Output setMode(Mode m);

  Mode mode() const { return mode_; }
  bool capsLock() const { return caps_; }
  bool isComposing() const { return ime_.isComposing(); }

 private:
  Options opt_;
  Mode mode_;
  bool caps_;
  hangul::HangulAutomaton ime_;
};

}  // namespace input
