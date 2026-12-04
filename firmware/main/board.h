#pragma once
//
// board — X4 의 단추 · 전지 · USB 꽂힘 · 잠.
//   - 앞 단추 넷(Back · Confirm · Left · Right)은 GPIO1, 옆 단추 둘(Up · Down)은 GPIO2 의
//     저항 사다리(ADC)다. 값과 경계는 SUMI InputManager 가 실제 기기에서 잰 것이다.
//   - 전원 단추는 GPIO3(누르면 낮음). 깊은 잠에서 깨운다.
//   - 전지는 GPIO0(나누기 × 2), USB 꽂힘은 GPIO20(높음).
//
#include <cstdint>

#include "esp_err.h"
#include "ladder.h"
#include "freertos/FreeRTOS.h"

namespace board {


// Kind · LONG_MS · 떨림 거르기(Debouncer)는 ladder.h 에 있다(맥에서 시험).

struct Event {
  Button button;
  Kind kind;
  uint32_t heldMs;
  int adc1, adc2;  // 그때의 ADC 값(사다리 점검용)
};

// 단추 작업을 띄우고 ADC · 핀을 준비한다.
esp_err_t init();

// 단추 일을 하나 꺼낸다. wait 동안 없으면 false.
bool nextEvent(Event* e, TickType_t wait);

const char* name(Button b);

int batteryMv();       // 전지 전압(mV). 못 읽으면 0
int batteryPercent();  // 0~100(SUMI 의 3차식). 못 읽으면 -1
bool usbConnected();

// 깊은 잠. 전원 단추를 떼기를 기다린 뒤 잔다. 전원 단추를 누르면 새로 켜진다.
[[noreturn]] void deepSleep();

}  // namespace board
