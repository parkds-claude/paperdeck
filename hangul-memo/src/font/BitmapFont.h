#pragma once
//
// BitmapFont — tools/make_font.py 가 만든 HMF1 흑백 글꼴을 읽는다.
// 글꼴 자료는 복사하지 않고 가리키기만 한다(플래시에 박힌 자료를 그대로 쓴다).
//
#include <cstddef>
#include <cstdint>

namespace font {

struct Glyph {
  const uint8_t* bits;  // 칸 높이 × stride 바이트, 왼쪽 비트가 MSB
  uint8_t advance;      // 다음 글자까지의 폭
  uint8_t width;        // 비트맵 폭(advance 보다 조금 넓을 수 있다)
  uint8_t stride;       // 한 줄 바이트 수 = (width + 7) / 8
};

class BitmapFont {
 public:
  BitmapFont();

  // 자료를 검사하고 쓴다. 모양이 틀리면 false.
  bool load(const uint8_t* data, size_t len);
  bool loaded() const { return data_ != nullptr; }

  int cellHeight() const { return cellHeight_; }
  int baseline() const { return baseline_; }
  int lineHeight() const { return lineHeight_; }
  uint32_t glyphCount() const { return glyphCount_; }

  // 글꼴에 있는 글자인가
  bool has(uint32_t cp) const;
  // 글리프. 없는 글자는 대체 글리프(□)를 준다.
  Glyph glyph(uint32_t cp) const;
  // 전진 폭. 줄바꿈 등 제어 글자는 0.
  int advance(uint32_t cp) const;

 private:
  long find(uint32_t cp) const;  // 글리프 번호, 없으면 -1
  Glyph at(uint32_t index) const;

  const uint8_t* data_;
  size_t len_;
  uint16_t cellHeight_, baseline_, lineHeight_, rangeCount_;
  uint32_t glyphCount_, replacement_;
  const uint8_t* ranges_;
  const uint8_t* glyphs_;
  const uint8_t* bitmaps_;
};

}  // namespace font
