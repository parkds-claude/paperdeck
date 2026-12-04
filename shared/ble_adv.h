#pragma once
//
// ble_adv — BLE 광고 자료(광고 + 찾기 응답의 AD 조각들)를 읽어 "짝짓기를 기다리는 키보드"를 가린다.
// ESP 머리 파일이 없다(맥에서 시험한다). keyboard_bt 의 BLE 찾기가 쓴다.
//
#include <cstddef>
#include <cstdint>

namespace bleadv {

struct Info {
  bool discoverable;    // Flags 의 LE 한정 · 일반 찾기 비트(짝짓기 대기)
  bool hidService;      // 16비트 서비스 목록에 HID(0x1812)
  uint16_t appearance;  // 모양(0 = 없음). 0x03C1 키보드, 0x03C2 마우스
  char name[32];        // 온전한 이름, 없으면 줄인 이름(넘치면 자른다)
};

// AD 조각들을 읽는다. 망가진 조각(길이가 자료 밖) · 길이 0 에서 멈춘다.
Info parse(const uint8_t* data, size_t len);

// 짝짓기를 기다리는 키보드인가: 찾기 비트가 있고, 모양이 키보드이거나
// HID 서비스를 알리면서 모양이 없음 · 일반 HID 다(마우스 · 조이스틱 등은 뺀다).
bool isPairingKeyboard(const Info& in);

}  // namespace bleadv
