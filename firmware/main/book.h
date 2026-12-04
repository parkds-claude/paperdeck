#pragma once
//
// book — 책 묶음(플래시 books 칸)의 꼴. 맥의 tools/bookpack 이 만들고 X4 의 reader 가 읽는다.
// ESP 머리 파일이 없다(맥에서 시험한다).
//
// 줄 나누기는 맥에서 미리 한다(X4 와 같은 글꼴 · 같은 폭). X4 는 쪽 하나를 읽어 줄마다 그리기만 한다.
//
// 묶음 꼴 v1(작은 끝):
//   머리 16바이트: "X4BK" · 판(u16 = 1) · 책 수(u16) · 쪽당 줄(u16) · 줄 폭 점(u16) · 0(u32)
//   책마다 96바이트: 제목 80바이트(UTF-8, 0 으로 채움) · 쪽 표 자리(u32) · 쪽 수(u32) · 글 자리(u32) · 글 길이(u32)
//   쪽 표: (쪽 수 + 1)개 u32. 글 자리에서 센 쪽의 시작. 쪽 k 는 글의 [표[k], 표[k+1]).
//   글: 줄을 '\n' 으로 가른 UTF-8. '\t' 로 시작하는 줄은 문단의 이어지는 줄(들여 쓴다).
//
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "font/BitmapFont.h"

namespace book {

const int TITLE_BYTES = 80;
const int MAX_BOOKS = 16;
const size_t MAX_PAGE_BYTES = 4096;  // 쪽 하나의 바이트 한도(X4 가 한 번에 읽는 양)

struct Line {
  std::string text;
  bool hang;  // 문단의 이어지는 줄(들여 쓴다)
};

// 묶음의 off 부터 len 바이트를 buf 로 읽는다. 못 읽으면 false.
typedef bool (*ReadFn)(void* ctx, uint32_t off, void* buf, size_t len);

class Shelf {
 public:
  // 머리와 책 표를 읽고 맞는지 본다. rows · width 가 묶음과 다르면(글꼴이나 배치가 바뀌었다) false.
  bool open(ReadFn read, void* ctx, uint32_t size, int rows, int width);
  const char* error() const { return error_; }  // open 이 false 일 때 까닭
  int count() const { return (int)books_.size(); }
  const std::string& title(int i) const { return books_[(size_t)i].title; }
  int pages(int i) const { return (int)books_[(size_t)i].pages; }
  // 책 i 의 쪽 k(0부터)를 줄로 읽는다. 범위 밖이거나 못 읽으면 false.
  bool page(int i, int k, std::vector<Line>& out) const;

 private:
  struct Entry {
    std::string title;
    uint32_t table, pages, text, textLen;
  };
  ReadFn read_ = nullptr;
  void* ctx_ = nullptr;
  int rows_ = 0;
  std::vector<Entry> books_;
  const char* error_ = "열지 않음";
};

// ---- 맥 쪽(묶기). X4 는 부르지 않는다. ----

struct Source {
  std::string title;
  std::vector<std::string> paras;  // 문단. "# " 로 시작하면 장 제목(새 쪽에서 시작하고 아래 한 줄을 띈다)
};

// 글꼴에 없는 글자를 비슷한 글자로 바꾼다(’ → ', … → ...). 바꿀 것이 없으면 '?' 로 두고 missing 에 센다.
// 줄바꿈 · 탭 같은 제어 글자는 빈칸으로 바꾼다.
std::string normalize(const font::BitmapFont& f, const std::string& utf8, int* missing);

// 한 문단을 width 점 안으로 나눈다. 둘째 줄부터는 hang 점 들여 쓴다(폭이 그만큼 좁다).
// 빈칸에서 나누고, 한 줄에 들지 않는 긴 낱말은 글자에서 자른다. 빈 문단은 빈 줄 하나.
std::vector<Line> wrap(const font::BitmapFont& f, const std::string& para, int width, int hang);

// 책들을 묶음 하나로 만든다. 문단은 normalize 를 거친다. missing 이 있으면 글꼴에 없는 글자 수를 센다.
std::string pack(const font::BitmapFont& f, const std::vector<Source>& books, int rows, int width, int hang,
                 int* missing = nullptr);

}  // namespace book
