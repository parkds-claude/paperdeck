#pragma once
//
// ReportDecoder — 키보드 부트 보고서(수정 키 1바이트 + 키 6칸)를 받아
// "새로 눌린 키"만 차례대로 낸다.
//
// 빠르게 칠 때는 앞 키를 떼기 전에 다음 키가 눌린다(롤오버).
// 그래서 보고서마다 앞 보고서와 견주어 새로 나타난 키만 낸다.
// 수정 키는 새로 눌린 순간에만 낸다(오른쪽 Alt 를 한/영으로 쓰기 위해).
//
#include <cstdint>

namespace input {

struct KeyDown {
  uint8_t usage;      // HID 사용 번호
  uint8_t modifiers;  // 그때 눌려 있던 수정 키(MOD_* 비트)
};

class ReportDecoder {
 public:
  static const int MAX_EVENTS = 14;  // 수정 키 8 + 키 6

  ReportDecoder() { reset(); }

  // 보고서 하나를 넣는다. 새로 눌린 키를 out 에 차례대로 넣고 개수를 돌려준다.
  // 키 칸에 0x01~0x03(ErrorRollOver 등)이 있으면 키 칸은 버리고 수정 키 변화만 낸다.
  int feed(uint8_t modifiers, const uint8_t keys[6], KeyDown out[MAX_EVENTS]);

  // 지금 누르고 있는 키 가운데 가장 나중에 눌린 것. 그 키를 떼면 0(자동 반복용).
  uint8_t heldKey() const;
  uint8_t modifiers() const { return mods_; }
  void reset();

 private:
  uint8_t mods_;
  uint8_t keys_[6];
  uint8_t last_;
};

}  // namespace input
