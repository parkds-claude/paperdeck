#include "input/KeyMap.h"

namespace input {

namespace {

// 0x1E..0x27: 숫자 줄
const char DIGIT[10] = {'1', '2', '3', '4', '5', '6', '7', '8', '9', '0'};
const char DIGIT_SHIFT[10] = {'!', '@', '#', '$', '%', '^', '&', '*', '(', ')'};

// 0x2C..0x38: 빈칸과 기호. 0x32(ISO #~)는 한국 · 미국 배열에 없어 \| 로 둔다.
const char PUNCT[13] = {' ', '-', '=', '[', ']', '\\', '\\', ';', '\'', '`', ',', '.', '/'};
const char PUNCT_SHIFT[13] = {' ', '_', '+', '{', '}', '|', '|', ':', '"', '~', '<', '>', '?'};

// 0x54..0x63: 숫자판(Num Lock 은 켜져 있다고 본다)
const char KEYPAD[16] = {'/', '*', '-', '+', 0, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '.'};

Key make(KeyKind kind, char ch = 0, bool letter = false) {
  Key k = {kind, ch, letter};
  return k;
}

}  // namespace

Key mapUsage(uint8_t u, bool shift) {
  if (u >= 0x04 && u <= 0x1D) {
    char c = (char)((shift ? 'A' : 'a') + (u - 0x04));
    return make(KeyKind::Char, c, true);
  }
  if (u >= 0x1E && u <= 0x27) return make(KeyKind::Char, shift ? DIGIT_SHIFT[u - 0x1E] : DIGIT[u - 0x1E]);
  if (u >= 0x2C && u <= 0x38) return make(KeyKind::Char, shift ? PUNCT_SHIFT[u - 0x2C] : PUNCT[u - 0x2C]);
  if (u == 0x64) return make(KeyKind::Char, shift ? '|' : '\\');  // ISO 의 왼쪽 \|
  if (u >= 0x54 && u <= 0x63) {
    if (u == 0x58) return make(KeyKind::Enter);
    return make(KeyKind::Char, KEYPAD[u - 0x54]);
  }
  if (u >= 0xE0 && u <= 0xE7) return make(KeyKind::Modifier);
  switch (u) {
    case 0x28: return make(KeyKind::Enter);
    case 0x29: return make(KeyKind::Escape);
    case 0x2A: return make(KeyKind::Backspace);
    case 0x2B: return make(KeyKind::Tab);
    case 0x39: return make(KeyKind::CapsLock);
    case 0x4A: return make(KeyKind::Home);
    case 0x4B: return make(KeyKind::PageUp);
    case 0x4C: return make(KeyKind::Delete);
    case 0x4D: return make(KeyKind::End);
    case 0x4E: return make(KeyKind::PageDown);
    case 0x4F: return make(KeyKind::Right);
    case 0x50: return make(KeyKind::Left);
    case 0x51: return make(KeyKind::Down);
    case 0x52: return make(KeyKind::Up);
    case 0x90: return make(KeyKind::Lang);
    default: return make(KeyKind::None);
  }
}

bool isRepeatable(uint8_t usage) {
  switch (mapUsage(usage, false).kind) {
    case KeyKind::Char:
    case KeyKind::Enter:
    case KeyKind::Backspace:
    case KeyKind::Delete:
    case KeyKind::Tab:
    case KeyKind::Left:
    case KeyKind::Right:
    case KeyKind::Up:
    case KeyKind::Down:
    case KeyKind::PageUp:
    case KeyKind::PageDown:
      return true;
    default:
      return false;
  }
}

}  // namespace input
