#pragma once
//
// wifi_menu — Ctrl+W 로 여는 Wi-Fi 화면. 메모 화면 대신 전자종이 전체를 쓴다.
//   1. 찾는다(받기를 멈춘 채) → 2. 목록(지금 보내기 · Wi-Fi 5개 · 다시 찾기)에서 위아래로 고르고 Enter
//   → 3. 모르는 Wi-Fi 이면 비밀번호를 친다 → 4. 붙어서 안 보낸 메모를 보낸다 → 5. 결과를 보이고 닫는다.
//   메뉴가 열린 동안 키보드 편집은 메모가 아니라 이 메뉴로 온다(feed).
//   설계: paperdiy-memo/docs/2026-12-03-notes-sync.md
//   X4 판: paperdiy-memo/main/wifi_menu.* 를 옮겨 왔다(2026-12-03). 그 파일은 PaperDIY 의 screen.h 를 부른다.
//   두 판은 같은 글이다. 한쪽을 고치면 다른 쪽도 고친다.
//
#include "link/MemoLink.h"

namespace wifimenu {

typedef bool (*SaveFn)();  // 지금 메모를 저장한다(실패하면 false)

void begin(SaveFn save);
bool active();
// 받기 작업에서 부른다(Ctrl+W). 다음 poll() 이 메뉴를 연다.
void requestOpen();
// 받기 작업에서, active() 일 때 받은 편집을 넘긴다.
void feed(const memolink::Packet& p);
// 큰 고리(main 작업)에서 부른다. 열 차례면 메뉴가 닫힐 때까지 돌아오지 않는다.
void poll();

}  // namespace wifimenu
