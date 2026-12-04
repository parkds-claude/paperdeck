#include "font/BitmapFont.h"

#include <cstring>

namespace font {

namespace {

const size_t HEAD = 24;
const size_t RANGE_SIZE = 12;
const size_t GLYPH_SIZE = 8;

uint16_t get16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
uint32_t get32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

}  // namespace

BitmapFont::BitmapFont()
    : data_(nullptr), len_(0), cellHeight_(0), baseline_(0), lineHeight_(0), rangeCount_(0),
      glyphCount_(0), replacement_(0), ranges_(nullptr), glyphs_(nullptr), bitmaps_(nullptr) {}

bool BitmapFont::load(const uint8_t* d, size_t len) {
  data_ = nullptr;
  if (d == nullptr || len < HEAD || memcmp(d, "HMF1", 4) != 0) return false;
  uint16_t cell = get16(d + 4), base = get16(d + 6), line = get16(d + 8), nr = get16(d + 10);
  uint32_t ng = get32(d + 12), repl = get32(d + 16);
  if (cell == 0 || base > cell || nr == 0 || ng == 0 || repl >= ng) return false;
  size_t tables = HEAD + (size_t)nr * RANGE_SIZE + (size_t)ng * GLYPH_SIZE;
  if (tables > len) return false;
  const uint8_t* rs = d + HEAD;
  const uint8_t* gs = rs + (size_t)nr * RANGE_SIZE;
  const uint8_t* bm = gs + (size_t)ng * GLYPH_SIZE;
  size_t bmLen = len - tables;

  // 범위: 코드 순서, 글리프 번호가 표 안
  uint32_t prevEnd = 0;
  for (uint16_t i = 0; i < nr; ++i) {
    uint32_t first = get32(rs + i * RANGE_SIZE), count = get32(rs + i * RANGE_SIZE + 4),
             base0 = get32(rs + i * RANGE_SIZE + 8);
    if (count == 0 || base0 > ng || count > ng - base0) return false;
    if (i > 0 && first < prevEnd) return false;
    prevEnd = first + count;
  }
  // 글리프: 비트맵이 자료 안
  for (uint32_t g = 0; g < ng; ++g) {
    const uint8_t* p = gs + (size_t)g * GLYPH_SIZE;
    uint32_t off = get32(p);
    uint8_t width = p[5];
    size_t need = (size_t)((width + 7) / 8) * cell;
    if (width == 0 || off > bmLen || need > bmLen - off) return false;
  }

  data_ = d;
  len_ = len;
  cellHeight_ = cell;
  baseline_ = base;
  lineHeight_ = line ? line : cell;
  rangeCount_ = nr;
  glyphCount_ = ng;
  replacement_ = repl;
  ranges_ = rs;
  glyphs_ = gs;
  bitmaps_ = bm;
  return true;
}

long BitmapFont::find(uint32_t cp) const {
  if (!data_) return -1;
  int lo = 0, hi = (int)rangeCount_ - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    const uint8_t* r = ranges_ + (size_t)mid * RANGE_SIZE;
    uint32_t first = get32(r), count = get32(r + 4);
    if (cp < first) {
      hi = mid - 1;
    } else if (cp >= first + count) {
      lo = mid + 1;
    } else {
      return (long)(get32(r + 8) + (cp - first));
    }
  }
  return -1;
}

Glyph BitmapFont::at(uint32_t index) const {
  const uint8_t* p = glyphs_ + (size_t)index * GLYPH_SIZE;
  Glyph g;
  g.bits = bitmaps_ + get32(p);
  g.advance = p[4];
  g.width = p[5];
  g.stride = (uint8_t)((g.width + 7) / 8);
  return g;
}

bool BitmapFont::has(uint32_t cp) const { return find(cp) >= 0; }

Glyph BitmapFont::glyph(uint32_t cp) const {
  if (!data_) {
    Glyph g = {nullptr, 0, 0, 0};
    return g;
  }
  long i = find(cp);
  return at(i >= 0 ? (uint32_t)i : replacement_);
}

int BitmapFont::advance(uint32_t cp) const {
  if (!data_ || cp < 0x20 || cp == 0x7F) return 0;
  return glyph(cp).advance;
}

}  // namespace font
