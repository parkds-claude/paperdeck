#include "status_text.h"

namespace statustext {

namespace {

const char* SEP = " · ";

bool known(int v) { return v >= 0 && v <= 100; }

std::string percent(int v) { return known(v) ? std::to_string(v) + "%" : "--%"; }

}  // namespace

Output compose(const Input& in) {
  const bool linked = in.paired && in.recent;
  Output o;

  o.left = in.name;
  o.left += SEP + in.state;
  o.left += SEP + std::to_string(in.length) + "자";
  if (in.full) o.left += std::string(SEP) + "가득";
  if (!in.sync.empty()) o.left += SEP + in.sync;

  o.stickLevel = -1;
  const bool resting = in.directBonded && !in.direct && !linked;  // 바로 붙는 키보드가 쉬는 중, Stick 도 없다
  if ((in.direct || resting) && !linked) {
    // 키보드가 화면에 바로 붙었고 Stick 은 없다: Stick 칸을 비운다(끊김 · 짝 없음은 쓰는 데 상관없다)
  } else if (!in.paired) {
    o.stick = "Stick 짝 없음";
  } else if (!in.recent) {
    o.stick = "Stick 끊김";
  } else {
    o.stick = "Stick " + percent(in.stickBattery);
    if (known(in.stickBattery)) o.stickLevel = in.stickBattery;
  }
  o.paper = (in.device.empty() ? std::string("Paper") : in.device) + " " + percent(in.paperBattery);
  o.paperLevel = known(in.paperBattery) ? in.paperBattery : -1;

  if (linked || in.direct || resting) {
    o.lang = in.ko ? "한" : "EN";
    o.keyboard = in.keyboard || in.direct ? "키보드" : "키보드 없음";
    if (resting) o.keyboard = "키보드 쉼";  // Craft 는 잠시 안 치면 스스로 끊고, 키를 누르면 다시 붙는다
    if (in.caps) o.keyboard = std::string("Caps") + SEP + o.keyboard;
  }
  return o;
}

}  // namespace statustext
