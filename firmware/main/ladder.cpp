// ladder — 단추 사다리 · 전지 셈(ESP 머리 파일 없음, 맥에서 시험한다).
#include "ladder.h"

#include <cmath>

namespace board {

Button buttonFromAdc1(int raw) {
  // 잰 값(평균): Back 3512, Confirm 2694, Left 1493, Right 5. 아무것도 안 누르면 3800 넘음.
  if (raw < 0 || raw > 3800) return Button::None;
  if (raw > 3100) return Button::Back;
  if (raw > 2090) return Button::Confirm;
  if (raw > 750) return Button::Left;
  return Button::Right;
}

Button buttonFromAdc2(int raw) {
  // 잰 값(평균): Up 2242, Down 5.
  if (raw < 0 || raw > 3800) return Button::None;
  if (raw > 1120) return Button::Up;
  return Button::Down;
}

int percentFromMv(int mv) {
  // SUMI 의 3차식은 3.3V 아래에서 다시 올라간다(3.0V → 14%). 그 아래는 0 으로 둔다.
  if (mv <= 3300) return 0;
  double v = mv / 1000.0;
  double y = -144.9390 * v * v * v + 1655.8629 * v * v - 6158.8520 * v + 7501.3202;
  if (y < 0) y = 0;
  if (y > 100) y = 100;
  return (int)lround(y);
}

int Debouncer::feed(Button now, uint32_t ms, Edge out[3]) {
  int n = 0;
  if (!started_) {
    started_ = true;
    last_ = now;
    if (now != Button::None) {
      stable_ = now;
      ignored_ = true;
    }
    return 0;
  }
  same_ = (now == last_) ? same_ + 1 : 0;
  last_ = now;
  if (same_ >= 1 && now != stable_) {
    if (stable_ != Button::None && !ignored_) out[n++] = Edge{stable_, Kind::Release, ms - pressedAt_};
    ignored_ = false;
    stable_ = now;
    if (stable_ != Button::None) {
      pressedAt_ = ms;
      longSent_ = false;
      out[n++] = Edge{stable_, Kind::Press, 0};
    }
  }
  if (stable_ != Button::None && !ignored_ && !longSent_ && ms - pressedAt_ >= LONG_MS) {
    longSent_ = true;
    out[n++] = Edge{stable_, Kind::Long, ms - pressedAt_};
  }
  return n;
}

}  // namespace board
