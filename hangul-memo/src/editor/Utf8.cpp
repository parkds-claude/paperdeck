#include "editor/Utf8.h"

namespace editor {

namespace {
const uint32_t BAD = 0xFFFD;
}

Utf8Reader::Utf8Reader(const std::string& s) : s_(s), i_(0) {
  if (s.size() >= 3 && (uint8_t)s[0] == 0xEF && (uint8_t)s[1] == 0xBB && (uint8_t)s[2] == 0xBF) i_ = 3;  // BOM
}

int Utf8Reader::peekByte() const { return done() ? -1 : (int)(uint8_t)s_[i_]; }

uint32_t Utf8Reader::next() {
  const size_t n = s_.size();
  if (i_ >= n) return 0;
  uint8_t c = (uint8_t)s_[i_];
  if (c < 0x80) {
    ++i_;
    return c;
  }
  int len;
  uint32_t cp, min;
  if ((c & 0xE0) == 0xC0) {
    len = 2; cp = c & 0x1F; min = 0x80;
  } else if ((c & 0xF0) == 0xE0) {
    len = 3; cp = c & 0x0F; min = 0x800;
  } else if ((c & 0xF8) == 0xF0) {
    len = 4; cp = c & 0x07; min = 0x10000;
  } else {
    ++i_;
    return BAD;
  }
  if (i_ + (size_t)len > n) {
    ++i_;
    return BAD;
  }
  for (int k = 1; k < len; ++k) {
    uint8_t cc = (uint8_t)s_[i_ + (size_t)k];
    if ((cc & 0xC0) != 0x80) {
      ++i_;  // 한 바이트만 건너뛰고 다시 맞춘다
      return BAD;
    }
    cp = (cp << 6) | (cc & 0x3F);
  }
  if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
    ++i_;
    return BAD;
  }
  i_ += (size_t)len;
  return cp;
}

std::vector<uint32_t> decodeUtf8(const std::string& s) {
  std::vector<uint32_t> out;
  out.reserve(s.size());
  Utf8Reader r(s);
  while (!r.done()) out.push_back(r.next());
  return out;
}

void appendUtf8(std::string& out, uint32_t cp) {
  if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = BAD;
  if (cp < 0x80) {
    out += (char)cp;
  } else if (cp < 0x800) {
    out += (char)(0xC0 | (cp >> 6));
    out += (char)(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    out += (char)(0xE0 | (cp >> 12));
    out += (char)(0x80 | ((cp >> 6) & 0x3F));
    out += (char)(0x80 | (cp & 0x3F));
  } else {
    out += (char)(0xF0 | (cp >> 18));
    out += (char)(0x80 | ((cp >> 12) & 0x3F));
    out += (char)(0x80 | ((cp >> 6) & 0x3F));
    out += (char)(0x80 | (cp & 0x3F));
  }
}

std::string encodeUtf8(const std::vector<uint32_t>& cps) {
  std::string out;
  out.reserve(cps.size() * 3);
  for (uint32_t cp : cps) appendUtf8(out, cp);
  return out;
}

}  // namespace editor
