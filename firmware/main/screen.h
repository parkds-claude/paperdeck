#pragma once
//
// screen — X4 전자종이(800×480 가로)에 메모를 그린다. PaperDIY 판과 같은 쓰임새다.
//   - 글 줄마다 서명(Editor::rowSignature)을 견주어 바뀐 줄만 그림판에 다시 그리고,
//     화면 전체(48KB)를 패널에 보내 빠른 갱신(약 0.42초)한다. 줄 범위만 보내면 이웃 줄이 흔들렸다(2026-12-03).
//   - 메모를 열 때 · 알림 뒤에는 반 갱신(약 1.6초), 켠 뒤 처음 한 번은 전체 갱신(약 3.6초).
//   - 빠른 갱신이 쌓이면 쉴 때 한 번 반 갱신해 잔상을 지운다.
//   - 배치와 그리기는 view(맥에서 시험), 패널은 epd 가 맡는다.
//
#include <cstddef>
#include <cstdint>
#include <vector>

#include "editor/Editor.h"
#include "esp_err.h"
#include "font/BitmapFont.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "view.h"

namespace screen {

const int INDENT_STEP = view::INDENT_STEP;
const int BULLET_SPACE = view::BULLET_SPACE;

typedef view::Status Status;
typedef void (*StatusFn)(Status* out);

int textWidth();                      // 글 칸 폭(점)
int rows(const font::BitmapFont& f);  // 보이는 줄 수

// 패널을 켠다. 아직 그리기 작업은 돌지 않는다.
// body: 본문 · 알림 글꼴. status: 상태 막대 글꼴(못 읽었으면 body 로 그린다).
esp_err_t init(const font::BitmapFont* body, const font::BitmapFont* status);
// 그리기 작업을 시작한다.
esp_err_t start(editor::Editor* ed, SemaphoreHandle_t edMu, StatusFn fn);

void kick();         // 다시 그릴 것이 생겼다
// 메모 타이핑의 빠른 갱신 파형(wave.h). 0 = 칩 기본. 다음 그림은 반 갱신으로 깨끗이 시작한다.
void setWave(int variant);
void requestFull();  // 잔상을 지우는 반 갱신

// 화면 전체에 두 줄 알림. 그리기 작업이 있으면 멈춘다.
void showMessage(const char* line1, const char* line2);
// 화면 전체에 여러 줄 알림(Wi-Fi 화면). 빈 줄("")은 한 줄 띈다. 그리기 작업이 있으면 멈춘다.
// fast 이면 빠른 갱신(잔상이 남을 수 있다, 메뉴 커서 옮기기용).
void showLines(const char* const* lines, int count, bool fast = false);
// 잠 화면(그림 + 아래 막대의 caption)을 그리고 패널을 재운다. 이 뒤로는 그리지 않는다.
// art 는 view::View::off 의 꼴(800×480 1비트). 없거나 크기가 틀리면 가운데에 이름 글자를 그린다.
void showOff(const char* caption, const uint8_t* art = nullptr, size_t artLen = 0);
// 책 쪽 한 장(reader). 그리기 작업이 있으면 멈춘다. fast 이면 빠른 갱신, 아니면 반 갱신.
void showPage(const Status& st, const std::vector<editor::Editor::Row>& rows, bool fast);
void resume();  // 알림 뒤 다시 메모 화면

}  // namespace screen
