#include "memo_name.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace memoname {

namespace {

const int CUT = -2;      // 창 끝에서 잘린 글자: 거기서 멈춘다
const int INVALID = -1;  // 깨진 바이트: 한 바이트 건너뛴다

bool isCont(unsigned char c) { return (c & 0xC0) == 0x80; }

// s[i..end) 에서 UTF-8 글자 하나를 읽는다. 읽은 바이트 수(1~4) 또는 CUT · INVALID.
// 너무 긴 꼴(overlong) · 서로게이트 · U+10FFFF 넘는 값은 깨진 것으로 본다(파일 이름에 쓰면 FAT 이 거절한다).
int decode(const std::string& s, size_t i, size_t end, uint32_t* cp) {
  const unsigned char c = (unsigned char)s[i];
  int len;
  uint32_t v;
  if (c < 0x80) {
    *cp = c;
    return 1;
  } else if ((c & 0xE0) == 0xC0) {
    len = 2;
    v = c & 0x1F;
  } else if ((c & 0xF0) == 0xE0) {
    len = 3;
    v = c & 0x0F;
  } else if ((c & 0xF8) == 0xF0) {
    len = 4;
    v = c & 0x07;
  } else {
    return INVALID;
  }
  for (int k = 1; k < len; ++k) {
    if (i + k >= end) return CUT;
    const unsigned char d = (unsigned char)s[i + k];
    if (!isCont(d)) return INVALID;
    v = (v << 6) | (d & 0x3F);
  }
  if ((len == 2 && v < 0x80) || (len == 3 && v < 0x800) || (len == 4 && v < 0x10000)) return INVALID;
  if ((v >= 0xD800 && v <= 0xDFFF) || v > 0x10FFFF) return INVALID;
  *cp = v;
  return len;
}

bool isLineEnd(uint32_t cp) { return cp == '\n' || cp == '\r'; }
bool isSpace(uint32_t cp) { return cp == ' ' || cp == '\t' || cp == 0xA0 || cp == 0x3000; }
bool isDropped(uint32_t cp) {
  if (cp < 0x20 || cp == 0x7F) return true;
  return cp != 0 && cp < 0x80 && std::strchr("/\\:*?\"<>|", (int)cp) != nullptr;
}

}  // namespace

std::string titleOf(const std::string& utf8) {
  const size_t end = utf8.size() < TITLE_SCAN_BYTES ? utf8.size() : TITLE_SCAN_BYTES;
  std::string out;
  int chars = 0;
  bool started = false;  // 첫 단어에 들어섰는가(앞 빈칸을 지났는가)
  size_t i = 0;
  while (i < end && chars < TITLE_MAX_CHARS) {
    uint32_t cp = 0;
    const int len = decode(utf8, i, end, &cp);
    if (len == CUT) break;
    if (len == INVALID) {
      ++i;
      continue;
    }
    if (isLineEnd(cp)) break;
    if (isSpace(cp)) {
      if (started) break;
    } else {
      started = true;
      if (!isDropped(cp)) {
        out.append(utf8, i, (size_t)len);
        ++chars;
      }
    }
    i += (size_t)len;
  }
  return out;
}

std::string fileNameOf(int n, const std::string& title) {
  char num[16];
  std::snprintf(num, sizeof(num), "%02d", n);
  std::string name = num;
  if (!title.empty()) name += "_" + title;
  return name + ".txt";
}

int numberOf(const std::string& name) {
  const size_t ext = 4;  // ".txt"
  if (name.size() <= ext || name.compare(name.size() - ext, ext, ".txt") != 0) return 0;
  size_t digits = 0;
  int n = 0;
  while (digits < name.size() && name[digits] >= '0' && name[digits] <= '9') {
    if (digits == 6) return 0;
    n = n * 10 + (name[digits] - '0');
    ++digits;
  }
  if (digits == 0 || n <= 0) return 0;
  const size_t rest = name.size() - ext;  // ".txt" 가 시작하는 자리
  if (digits == rest) return n;            // 0001.txt · 01.txt
  if (name[digits] == '_') return n;       // 01_제목.txt
  return 0;
}

bool caseOnlyDiffers(const std::string& a, const std::string& b) {
  if (a == b || a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    char x = a[i], y = b[i];
    if (x >= 'A' && x <= 'Z') x = (char)(x - 'A' + 'a');
    if (y >= 'A' && y <= 'Z') y = (char)(y - 'A' + 'a');
    if (x != y) return false;
  }
  return true;
}

bool isTempName(const std::string& name) {
  if (name.size() != 8 || name.compare(4, 4, ".tmp") != 0) return false;
  for (int i = 0; i < 4; ++i) {
    if (name[i] < '0' || name[i] > '9') return false;
  }
  return true;
}

std::string labelOf(const std::string& fileName) {
  const size_t ext = 4;
  if (fileName.size() >= ext && fileName.compare(fileName.size() - ext, ext, ".txt") == 0) {
    return fileName.substr(0, fileName.size() - ext);
  }
  return fileName;
}

}  // namespace memoname
