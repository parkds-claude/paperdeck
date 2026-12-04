#pragma once
//
// hidmap — HID 보고서 지도(Report Map)에서 키보드 입력 보고서 ID 를 찾는다. ESP 머리 파일이 없다(맥에서 시험).
//   X4 가 BLE 키보드를 바로 받을 때 쓴다. 키보드는 마우스 · 소비자 키(소리 크기) 보고서를 함께 보내므로
//   키보드 묶음(Generic Desktop 0x01 의 Keyboard 0x06 · Keypad 0x07)에 든 입력 보고서만 고른다.
//
#include <cstddef>
#include <cstdint>

namespace hidmap {

const int MAX_IDS = 4;

struct Keyboards {
  int count;
  uint8_t ids[MAX_IDS];  // 보고서 ID. 지도가 ID 를 쓰지 않으면 0
};

Keyboards keyboardInputs(const uint8_t* map, size_t len);
bool has(const Keyboards& k, uint8_t id);

}  // namespace hidmap
