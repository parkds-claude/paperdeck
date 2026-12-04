#pragma once
//
// reader — 책 읽기 화면. 메모 화면에서 Back 단추로 열고 Back 으로 닫는다(2026-12-03).
//   책은 플래시의 books 칸(1MB)에 맥이 미리 줄을 나눠 넣어 둔다(tools/books.sh, 꼴은 book.h).
//   Up · Down = 앞 · 다음 쪽, Left · Right = 앞 · 다음 책, Confirm = 화면 새로 그리기(잔상 지우기),
//   Back = 메모로, 전원 = 잠. 키보드로 글을 치면 메모로 돌아간다(친 글은 메모에 들어간다).
//   책마다 읽던 쪽을 NVS 에 적어 두고 다시 열면 그 쪽부터 보인다.
//   갱신은 SUMI 와 같다: 처음 · 책 바꿈은 반 갱신, 쪽 넘김은 빠른 갱신, 15쪽마다 반 갱신.
//
#include <cstdint>

#include "font/BitmapFont.h"
#include "screen.h"

namespace reader {

struct Hooks {
  screen::StatusFn status;  // 상태 막대의 전지 · 키보드 조각(메모 화면과 같은 것)
  void (*sleep)(bool idle);  // 저장하고 깊은 잠(저장이 안 되면 돌아온다)
  uint32_t idleMs;           // 이만큼 단추가 없으면 잔다(USB 가 꽂혀 있으면 자지 않는다)
};

bool active();
// 받기 작업에서: 키보드 편집이 왔다. 읽기 화면을 닫는다.
void requestClose();
// 큰 고리(main 작업)에서. 닫힐 때까지 돌아오지 않는다. 돌아온 뒤 부른 쪽이 screen::resume() 한다.
void run(const font::BitmapFont& body, const Hooks& hooks);

}  // namespace reader
