#pragma once
//
// status_text — 상태 막대(화면 맨 아래 검정 줄)에 보일 글을 만든다. ESP 머리 파일이 없다(맥에서 시험).
//
//   왼쪽:   03_다이널리스.txt · 저장됨 · 120자 · 앱 3 남음
//   오른쪽: (그림)Stick 100%  (그림)Paper 100%  [한]  키보드      ← 오른쪽 끝에 붙인다
//
// 2026-12-03 사용자 요청: 맨 왼쪽은 파일 이름, Stick · Paper 는 오른쪽, 한/영은 상자로 감싼다.
// 그림(배터리)과 상자는 screen 이 그린다. 여기서는 조각 글과 배터리 값만 낸다.
// 넘치면 screen 이 왼쪽 글의 끝을 자른다. 오른쪽 조각은 잘리지 않는다.
// 막대에는 "전지" · "수신기" · "화면" 이라는 낱말을 쓰지 않는다.
//
#include <cstddef>
#include <string>

namespace statustext {

struct Input {
  bool paired;        // 짝지은 Stick 이 있다
  bool recent;        // 5초 안에 Stick 에서 무엇이든 받았다
  bool ko;            // Stick 이 한글 모드다
  bool caps;          // Caps Lock
  bool keyboard;      // 키보드가 Stick 에 붙어 있다
  int stickBattery;   // 0..100. 그 밖의 값은 모름(--%)
  int paperBattery;   // 0..100. 그 밖의 값은 모름(--%)
  std::string name;   // 파일 이름(03_다이널리스.txt)
  std::string state;  // 저장됨 · 고침 · 저장 실패 …
  size_t length;      // 글자 수
  bool full;          // 글 길이 한도에 닿았다
  std::string sync;   // 메모 앱 보내기 상태(앱 3 남음). 없으면 빈 글
  std::string device; // 화면 기기 이름. 비우면 Paper. X4 는 "X4"
  bool direct = false; // 키보드가 화면에 바로 붙어 있다(X4 BLE). ko · caps 는 그 키보드의 것
  bool directBonded = false; // 화면이 기억한 BLE 키보드가 있다(쉬느라 끊겼을 수 있다)
};

struct Output {
  std::string left;      // 파일 이름 · 저장 상태 · 글자 수 · 보내기 상태
  std::string stick;     // Stick 100% · Stick --% · Stick 끊김 · Stick 짝 없음. direct 이고 Stick 이 없으면 빈 글(칸을 그리지 않는다)
  int stickLevel;        // 배터리 그림에 채울 값 0..100. 모르거나 끊겼으면 -1(빈 그림)
  std::string paper;     // Paper 100% · Paper --%
  int paperLevel;        // 0..100 또는 -1
  std::string lang;      // 상자 안 글: 한 · EN. Stick 이 끊겼고 direct 도 아니면 빈 글(상자를 그리지 않는다)
  std::string keyboard;  // 키보드 · 키보드 없음 · 키보드 쉼(바로 붙는 키보드가 쉬는 중) · Caps · 키보드. 아무 키보드 길도 없으면 빈 글
};

Output compose(const Input& in);

}  // namespace statustext
