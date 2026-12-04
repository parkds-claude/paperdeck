#include "input/ReportDecoder.h"

namespace input {

namespace {

const uint8_t ERROR_ROLLOVER = 0x01;  // 키를 너무 많이 눌렀다는 표시(0x02, 0x03 도 오류 값)

bool contains(const uint8_t keys[6], uint8_t u) {
  for (int i = 0; i < 6; ++i) {
    if (keys[i] == u) return true;
  }
  return false;
}

}  // namespace

int ReportDecoder::feed(uint8_t modifiers, const uint8_t keys[6], KeyDown out[MAX_EVENTS]) {
  bool error = false;
  for (int i = 0; i < 6; ++i) {
    if (keys[i] >= ERROR_ROLLOVER && keys[i] <= 0x03) error = true;
  }

  int n = 0;
  // 1. 새로 눌린 수정 키(0xE0 + 비트 번호). Shift 와 글쇠가 한 보고서에 오면 Shift 가 먼저다.
  //    오류 보고서에서도 수정 키 바이트는 믿을 수 있다(HID 규격). 오른쪽 Alt(한/영)를 잃지 않는다.
  uint8_t pressed = (uint8_t)(modifiers & ~mods_);
  for (int b = 0; b < 8; ++b) {
    if (pressed & (1u << b)) {
      out[n].usage = (uint8_t)(0xE0 + b);
      out[n].modifiers = modifiers;
      ++n;
    }
  }
  mods_ = modifiers;
  if (error) return n;  // 키 칸은 믿을 수 없다: 눌린 키 상태는 그대로 둔다
  // 2. 새로 눌린 키(보고서 칸 차례). 같은 키가 두 칸에 있으면 한 번만.
  for (int i = 0; i < 6; ++i) {
    uint8_t u = keys[i];
    if (u == 0 || contains(keys_, u)) continue;
    bool dup = false;
    for (int j = 0; j < i; ++j) {
      if (keys[j] == u) dup = true;
    }
    if (dup) continue;
    out[n].usage = u;
    out[n].modifiers = modifiers;
    ++n;
    last_ = u;
  }

  for (int i = 0; i < 6; ++i) keys_[i] = keys[i];
  if (last_ != 0 && !contains(keys_, last_)) last_ = 0;
  return n;
}

uint8_t ReportDecoder::heldKey() const { return last_; }

void ReportDecoder::reset() {
  mods_ = 0;
  for (int i = 0; i < 6; ++i) keys_[i] = 0;
  last_ = 0;
}

}  // namespace input
