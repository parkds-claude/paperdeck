#pragma once
//
// ladder — X4 단추 사다리(ADC 값 → 단추)와 전지 백분율 셈. ESP 머리 파일이 없어 맥에서 시험한다.
// 값은 SUMI InputManager · BatteryMonitor 가 실제 X4 에서 잰 것이다.
//
#include <cstdint>

namespace board {

enum class Button : uint8_t { Back, Confirm, Left, Right, Up, Down, Power, None };

// ADC 값으로 단추를 고른다. 없으면 None.
Button buttonFromAdc1(int raw);  // GPIO1: Back · Confirm · Left · Right
Button buttonFromAdc2(int raw);  // GPIO2: Up · Down

// 전지 전압(mV) → 0~100
int percentFromMv(int mv);

enum class Kind : uint8_t {
  Press,    // 눌림(떨림 거른 뒤)
  Release,  // 뗌. heldMs 에 누른 시간
  Long,     // LONG_MS 를 넘게 누르고 있음(뗄 때까지 한 번)
};

const uint32_t LONG_MS = 2000;

struct Edge {
  Button button;
  Kind kind;
  uint32_t heldMs;
};

// 단추 떨림 거르기. 10ms 마다 읽은 단추를 넣으면 눌림 · 뗌 · 길게를 낸다. 두 번 잇달아 같아야 믿는다.
// 켤 때(처음 넣은 값) 이미 눌려 있던 단추는 한 번 뗄 때까지 아무 일도 내지 않는다:
// 전원 단추로 깨운 손을 늦게 떼면 그 뗌으로 곧바로 다시 자는 것을 막는다(2026-12-03 검토).
class Debouncer {
 public:
  // out 에 일을 적고 그 수(0~2)를 돌려준다. ms 는 켠 뒤 밀리초.
  int feed(Button now, uint32_t ms, Edge out[3]);

 private:
  bool started_ = false;
  Button stable_ = Button::None;
  Button last_ = Button::None;
  int same_ = 0;
  uint32_t pressedAt_ = 0;
  bool longSent_ = false;
  bool ignored_ = false;  // stable_ 은 켤 때부터 눌려 있던 단추다
};

}  // namespace board
