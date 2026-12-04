#pragma once
//
// KeyMap — HID 키보드 사용 번호(usage)를 글쇠로 바꾼다.
//
// 키보드는 미국(US) 배열 값을 보낸다. 한국 키보드도 글쇠 자리 값은 같다.
// 한글 자모로 바꾸는 일은 InputMethod 가 한다. 이 파일은 배열만 안다.
// 하드웨어 · 프레임워크에 기대지 않는다(맥에서 g++ 로 시험한다).
//
#include <cstdint>

namespace input {

// 부트 보고서 첫 바이트(수정 키) 비트
enum : uint8_t {
  MOD_LCTRL = 0x01,
  MOD_LSHIFT = 0x02,
  MOD_LALT = 0x04,
  MOD_LGUI = 0x08,
  MOD_RCTRL = 0x10,
  MOD_RSHIFT = 0x20,
  MOD_RALT = 0x40,
  MOD_RGUI = 0x80,
};

// 자주 쓰는 사용 번호
enum : uint8_t {
  USAGE_A = 0x04,
  USAGE_ENTER = 0x28,
  USAGE_ESCAPE = 0x29,
  USAGE_BACKSPACE = 0x2A,
  USAGE_TAB = 0x2B,
  USAGE_SPACE = 0x2C,
  USAGE_CAPSLOCK = 0x39,
  USAGE_DELETE = 0x4C,
  USAGE_RIGHT = 0x4F,
  USAGE_LEFT = 0x50,
  USAGE_DOWN = 0x51,
  USAGE_UP = 0x52,
  USAGE_LANG1 = 0x90,  // 한/영
  USAGE_LANG2 = 0x91,  // 한자
  USAGE_LCTRL = 0xE0,
  USAGE_LSHIFT = 0xE1,
  USAGE_LALT = 0xE2,
  USAGE_LGUI = 0xE3,
  USAGE_RCTRL = 0xE4,
  USAGE_RSHIFT = 0xE5,
  USAGE_RALT = 0xE6,
  USAGE_RGUI = 0xE7,
};

enum class KeyKind : uint8_t {
  None,       // 쓰지 않는 글쇠(F1 등)
  Char,       // 글자(빈칸 포함)
  Enter,
  Backspace,
  Delete,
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
  CapsLock,
  Lang,       // 한/영(LANG1)
  Modifier,   // Ctrl · Shift · Alt · GUI
};

struct Key {
  KeyKind kind;
  char ch;      // kind == Char 일 때: US 배열 글자, Shift 를 반영했다. Caps Lock 은 반영하지 않는다
  bool letter;  // ch 가 영문자인가(Caps Lock 은 영문자에만 걸린다)
};

// 사용 번호 하나를 글쇠로 바꾼다. shift = Shift 를 누르고 있는가.
Key mapUsage(uint8_t usage, bool shift);

// 누르고 있으면 되풀이되는 글쇠인가(글자 · 지우기 · 화살표 · Enter · Tab).
bool isRepeatable(uint8_t usage);

}  // namespace input
