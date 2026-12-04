#pragma once
//
// hotkey — X4 가 편집기보다 먼저 가로채는 키보드 단축키. ESP 머리 파일이 없다(맥에서 시험).
//   Ctrl(또는 ⌘ · 윈도 키)과 함께 누른 글쇠만 본다. Stick 길과 바로 붙은 키보드 길이 같다.
//
#include "link/MemoLink.h"

namespace hotkey {

enum class Key : uint8_t {
  None,
  Wifi,     // Ctrl+W: Wi-Fi 화면(메모 앱 보내기)
  Wave,     // Ctrl+9: 타이핑 파형 바꾸기
  Refresh,  // Ctrl+R: 화면을 지금 새로 그린다(잔상 지우기, 약 1.5초)
};

Key of(const memolink::Packet& p);

}  // namespace hotkey
