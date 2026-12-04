#pragma once
//
// view — X4 메모 화면(800×480 가로)의 배치와 그리기. ESP 머리 파일이 없다(맥에서 시험한다).
// 그림판(canvas)에만 그린다. 패널로 보내기와 갱신은 screen 이 한다.
//
//   맨 위 줄  0..33   제목 전체 + (저장 13:42). 작은 글꼴(19px), 흰 바탕, 아래에 가는 줄
//   글 줄    36..442  본문 글꼴(26px, 줄 37) 11줄
//   상태 막대 446..479 검정 바탕 · 흰 글씨(19px)
//                     왼쪽: 파일 이름 · 저장 상태 · 글자 수 · 보내기 상태(넘치면 끝을 "…" 로 자른다)
//                     오른쪽 끝: (그림)Stick 80%  (그림)X4 95%  [한]  키보드
//
// 그리는 모양은 PaperDIY 판(paperdiy-memo/main/screen.cpp)을 따랐다.
//
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "canvas.h"
#include "editor/Editor.h"
#include "font/BitmapFont.h"

namespace view {

const int MARGIN_X = 10;
const int HEADER_H = 34;      // 맨 위 줄(아래 2점은 가는 줄)
const int TEXT_TOP = 36;      // 첫 글 줄의 위 끝
const int BAR_TOP = 446;      // 검정 상태 막대의 위 끝(아래 끝은 화면 끝)
const int INDENT_STEP = 26;   // 항목 한 단계의 들여쓰기(점). Editor::Indent 의 step
const int BULLET_SPACE = 26;  // 글머리표(•) 자리의 폭(점). Editor::Indent 의 bullet
const int SELECT_EMPTY_W = 8;  // 고른 빈 줄(Ctrl+A)에 그리는 검정 칸의 폭(점)

// 상태 막대 · 맨 위 줄의 조각(PaperDIY 판과 같은 꼴).
struct Status {
  char title[256];    // 맨 위 줄: 제목 전체(첫 문단). 넘치면 끝을 자른다
  char saved[40];     // 맨 위 줄: 제목 뒤 (저장 13:42). 잘리지 않는다
  char left[192];     // 파일 이름 · 저장 상태 · 글자 수 · 보내기 상태. 넘치면 끝을 자른다
  char stick[40];     // Stick 80%. 앞에 전지 그림
  int stickLevel;     // 전지 그림에 채울 값 0..100, 모르면 -1(빈 그림)
  char paper[40];     // X4 95%. 앞에 전지 그림
  int paperLevel;
  char lang[16];      // 한 · EN. 상자로 감싼다. 빈 글이면 그리지 않는다
  char keyboard[64];  // 키보드 · 키보드 없음. 빈 글이면 그리지 않는다
};

int textWidth();                        // 글 칸 폭(점)
int rows(const font::BitmapFont& body);  // 보이는 글 줄 수

// UTF-8 글을 room 점 안에 맞춘다. 넘치면 끝을 자르고 "…" 를 붙인다.
std::vector<uint32_t> fit(const font::BitmapFont& f, const std::string& utf8, int room);

// 알림 화면에서 count 줄의 첫 줄 위 끝과 줄 사이. 줄이 많으면 줄 사이를 줄인다.
void linesLayout(const font::BitmapFont& f, int count, int* top, int* step);

uint32_t hashHeader(const Status& st);  // 맨 위 줄이 바뀌었나
uint32_t hashStatus(const Status& st);  // 상태 막대가 바뀌었나

class View {
 public:
  // small 을 못 읽었으면 body 를 두 번 넘긴다.
  View(canvas::Canvas& cv, const font::BitmapFont& body, const font::BitmapFont& small)
      : cv_(cv), body_(body), small_(small) {}

  int lineHeight() const { return body_.lineHeight(); }
  int rowTop(int r) const { return TEXT_TOP + r * lineHeight(); }

  void row(int r, const editor::Editor::Row& row);  // 글 줄 하나(줄 칸을 먼저 지운다)
  void header(const Status& st);
  void status(const Status& st);
  // 화면 전체 알림. 빈 글("")은 한 줄 띈다. 화면에 들어가지 않는 줄은 버린다.
  void lines(const char* const* lines, int count);
  // 잠 화면: 그림(또는 가운데 이름) + 아래 막대에 caption.
  // art: 800×480 1비트(줄마다 100바이트, 왼쪽 비트가 MSB, 1 = 검정, tools/make_off_screen.py).
  // 크기가 맞지 않거나 없으면 가운데에 "종이덱" 글자를 그린다.
  void off(const char* caption, const uint8_t* art = nullptr, size_t artLen = 0);
  // 책 쪽: 화면을 지우고 맨 위 줄(st.title · st.saved) · 글 줄 · 상태 막대를 그린다.
  void page(const Status& st, const std::vector<editor::Editor::Row>& rows);

 private:
  int glyph(const font::BitmapFont& f, uint32_t cp, int x, int top, bool black);
  int drawText(const font::BitmapFont& f, const std::vector<uint32_t>& cps, int x, int top, bool black);
  void battery(int x, int cy, int level);
  void frame(int x, int y, int w, int h);  // 흰 테두리(검정 막대 위)

  canvas::Canvas& cv_;
  const font::BitmapFont& body_;
  const font::BitmapFont& small_;
};

}  // namespace view
