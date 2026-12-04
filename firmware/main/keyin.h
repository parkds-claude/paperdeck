#pragma once
//
// keyin — X4 가 BLE 키보드를 바로 받을 때의 입력 고리. ESP 머리 파일이 없다(맥에서 시험).
//   키 보고서 → 새로 눌린 키(ReportDecoder) → 한글 조합(InputMethod) → memolink 꾸러미.
//   Stick(coreink-keyboard/main/main.cpp)의 Pipeline · inputTask 를 옮겼다. 꾸러미는 Stick 이 보내는 것과 같아서
//   X4 의 onPacket 이 두 길을 똑같이 처리한다.
//
#include <cstdint>
#include "input/InputMethod.h"
#include "input/ReportDecoder.h"
#include "link/MemoLink.h"

namespace keyin {

const uint32_t REPEAT_DELAY_MS = 450;     // 키를 누르고 이만큼 뒤에 되풀이를 시작한다(Stick 과 같다)
const uint32_t REPEAT_INTERVAL_MS = 45;   // 되풀이 사이
const uint32_t REPEAT_MAX_MS = 8000;      // 뗀 보고서를 잃었을 때 끝없이 되풀이하지 않게
const uint32_t NO_WAIT = 0xFFFFFFFFu;     // tick: 되풀이가 없다

typedef void (*Sink)(const memolink::Packet& p, void* ctx);

class Pipeline {
 public:
  Pipeline(Sink sink, void* ctx);

  // 키 보고서 하나. now 는 ms
  void report(uint8_t modifiers, const uint8_t keys[6], uint32_t now);
  // 조합 중인 글자를 확정해 내보낸다(저장 · 잠 · 메모 넘기기 앞)
  void commit();
  // 키보드가 끊겼다: 조합 글자를 확정하고 눌린 키를 잊는다
  void disconnected();
  // 되풀이할 때가 되었으면 낸다. 다음에 부를 때까지 남은 ms(되풀이가 없으면 NO_WAIT)
  uint32_t tick(uint32_t now);

  bool ko() const;
  bool caps() const;
  bool composing() const;

 private:
  void emit(const input::Output& o);
  uint8_t flags() const;

  Sink sink_;
  void* ctx_;
  input::ReportDecoder dec_;
  input::InputMethod im_;
  uint32_t lastPreedit_;
  uint8_t lastFlags_;
  uint8_t repeatKey_;
  uint32_t repeatAt_;
  uint32_t repeatStart_;
};

}  // namespace keyin
