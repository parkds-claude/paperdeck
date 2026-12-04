#pragma once
//
// canvas — 800×480 흑백 1비트 화면 버퍼에 그린다(ESP 머리 파일 없음, 맥에서도 시험한다).
// 버퍼 꼴은 패널 RAM 과 같다: 한 줄 100바이트, 비트 1 = 흰색, 0 = 검정, 왼쪽 비트가 MSB.
// flip 이면 180도 돌려 그린다(X4 를 어느 쪽으로 세우느냐에 맞춘다). 그리는 쪽은 늘 논리 좌표를 쓴다.
//
#include <cstdint>

#include "font/BitmapFont.h"

namespace canvas {

const int W = 800;
const int H = 480;
const int STRIDE = W / 8;
const int BYTES = STRIDE * H;

class Canvas {
 public:
  Canvas(uint8_t* buf, bool flip) : buf_(buf), flip_(flip) {}

  uint8_t* data() { return buf_; }
  bool flip() const { return flip_; }

  void clear();                                        // 모두 흰색
  void fill(int x, int y, int w, int h, bool black);  // 네모 채우기(화면 밖은 자른다)
  void pixel(int x, int y, bool black);
  bool isBlack(int x, int y) const;  // 시험용

  // 글리프 하나를 칸 맨 위 top 에 그린다. black = false 면 흰 글자(검정 바탕 위).
  void glyph(const font::Glyph& g, int cellHeight, int x, int top, bool black);

  // UTF-8 한 줄을 그리고 끝 x 를 돌려준다. maxX 를 넘는 글자는 그리지 않는다.
  int text(const font::BitmapFont& f, const char* utf8, int x, int top, bool black, int maxX = W);

  // 논리 줄 y..y+h 가 패널의 어느 줄 범위인가(부분 갱신에 쓴다)
  void panelRows(int y, int h, int* py, int* ph) const;

 private:
  uint8_t* buf_;
  bool flip_;
};

// UTF-8 한 줄의 폭(점)
int textWidth(const font::BitmapFont& f, const char* utf8);

// UTF-8 에서 글자 하나를 읽고 다음 자리를 돌려준다. 깨진 바이트는 U+FFFD.
const char* nextCodePoint(const char* p, uint32_t* cp);

}  // namespace canvas
