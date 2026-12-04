#include "canvas.h"

#include <cstring>

namespace canvas {

void Canvas::clear() { memset(buf_, 0xFF, BYTES); }

void Canvas::pixel(int x, int y, bool black) {
  if (x < 0 || y < 0 || x >= W || y >= H) return;
  if (flip_) {
    x = W - 1 - x;
    y = H - 1 - y;
  }
  uint8_t& b = buf_[y * STRIDE + x / 8];
  uint8_t bit = (uint8_t)(0x80 >> (x % 8));
  if (black) {
    b = (uint8_t)(b & ~bit);
  } else {
    b = (uint8_t)(b | bit);
  }
}

bool Canvas::isBlack(int x, int y) const {
  if (x < 0 || y < 0 || x >= W || y >= H) return false;
  if (flip_) {
    x = W - 1 - x;
    y = H - 1 - y;
  }
  return (buf_[y * STRIDE + x / 8] & (0x80 >> (x % 8))) == 0;
}

void Canvas::fill(int x, int y, int w, int h, bool black) {
  if (x < 0) {
    w += x;
    x = 0;
  }
  if (y < 0) {
    h += y;
    y = 0;
  }
  if (x + w > W) w = W - x;
  if (y + h > H) h = H - y;
  if (w <= 0 || h <= 0) return;
  if (flip_) {
    x = W - x - w;
    y = H - y - h;
  }
  // 바이트 단위로 채운다. 양 끝 바이트만 비트로.
  for (int row = y; row < y + h; ++row) {
    uint8_t* line = buf_ + row * STRIDE;
    int a = x, b = x + w;  // [a, b)
    while (a < b && (a % 8) != 0) {
      uint8_t bit = (uint8_t)(0x80 >> (a % 8));
      line[a / 8] = black ? (uint8_t)(line[a / 8] & ~bit) : (uint8_t)(line[a / 8] | bit);
      ++a;
    }
    int fullEnd = b - (b % 8);
    if (a < fullEnd) {
      memset(line + a / 8, black ? 0x00 : 0xFF, (size_t)(fullEnd - a) / 8);
      a = fullEnd;
    }
    while (a < b) {
      uint8_t bit = (uint8_t)(0x80 >> (a % 8));
      line[a / 8] = black ? (uint8_t)(line[a / 8] & ~bit) : (uint8_t)(line[a / 8] | bit);
      ++a;
    }
  }
}

void Canvas::glyph(const font::Glyph& g, int cellHeight, int x, int top, bool black) {
  if (!g.bits) return;
  for (int r = 0; r < cellHeight; ++r) {
    const uint8_t* row = g.bits + r * g.stride;
    for (int c = 0; c < g.width; ++c) {
      if (row[c / 8] & (0x80 >> (c % 8))) pixel(x + c, top + r, black);
    }
  }
}

int Canvas::text(const font::BitmapFont& f, const char* utf8, int x, int top, bool black, int maxX) {
  const char* p = utf8;
  while (*p) {
    uint32_t cp;
    p = nextCodePoint(p, &cp);
    int adv = f.advance(cp);
    if (adv <= 0) continue;
    if (x + adv > maxX) break;
    glyph(f.glyph(cp), f.cellHeight(), x, top, black);
    x += adv;
  }
  return x;
}

void Canvas::panelRows(int y, int h, int* py, int* ph) const {
  if (y < 0) {
    h += y;
    y = 0;
  }
  if (y + h > H) h = H - y;
  if (h < 0) h = 0;
  *py = flip_ ? H - y - h : y;
  *ph = h;
}

int textWidth(const font::BitmapFont& f, const char* utf8) {
  int w = 0;
  const char* p = utf8;
  while (*p) {
    uint32_t cp;
    p = nextCodePoint(p, &cp);
    w += f.advance(cp);
  }
  return w;
}

const char* nextCodePoint(const char* s, uint32_t* cp) {
  const unsigned char* p = (const unsigned char*)s;
  unsigned char c = p[0];
  int extra;
  uint32_t v;
  if (c < 0x80) {
    *cp = c;
    return s + 1;
  } else if ((c & 0xE0) == 0xC0) {
    extra = 1;
    v = c & 0x1F;
  } else if ((c & 0xF0) == 0xE0) {
    extra = 2;
    v = c & 0x0F;
  } else if ((c & 0xF8) == 0xF0) {
    extra = 3;
    v = c & 0x07;
  } else {
    *cp = 0xFFFD;
    return s + 1;
  }
  for (int i = 1; i <= extra; ++i) {
    if ((p[i] & 0xC0) != 0x80) {
      *cp = 0xFFFD;
      return s + i;  // 끝(0)이나 깨진 바이트에서 멈춘다
    }
    v = (v << 6) | (p[i] & 0x3F);
  }
  *cp = v;
  return s + 1 + extra;
}

}  // namespace canvas
