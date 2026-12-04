// bookpack — 맥에서 책 글(tools/epub2txt.py 가 만든 .txt)을 X4 책 묶음(books 칸)으로 묶는다.
// X4 와 같은 글꼴(main/font/hmf26.bin)과 같은 배치(view)로 줄을 나눈다. 꼴은 main/book.h.
//
// 쓰는 법: tools/books.sh 가 부른다.
//   bookpack 글꼴.bin 나올.bin 칸크기 책1.txt [책2.txt …]
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "book.h"
#include "view.h"

static bool readAll(const char* path, std::string& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  return true;
}

int main(int argc, char** argv) {
  if (argc < 5) {
    fprintf(stderr, "쓰는 법: bookpack 글꼴.bin 나올.bin 칸크기 책1.txt [책2.txt ...]\n");
    return 2;
  }
  std::string fontData;
  font::BitmapFont f;
  if (!readAll(argv[1], fontData) || !f.load((const uint8_t*)fontData.data(), fontData.size())) {
    fprintf(stderr, "글꼴을 읽지 못했다: %s\n", argv[1]);
    return 1;
  }
  const unsigned long room = strtoul(argv[3], nullptr, 0);
  std::vector<book::Source> books;
  for (int i = 4; i < argc; ++i) {
    std::string text;
    if (!readAll(argv[i], text)) {
      fprintf(stderr, "책을 읽지 못했다: %s\n", argv[i]);
      return 1;
    }
    book::Source s;
    size_t start = 0;
    bool first = true;
    while (start < text.size()) {
      size_t nl = text.find('\n', start);
      if (nl == std::string::npos) nl = text.size();
      const std::string line = text.substr(start, nl - start);
      if (first) {
        s.title = line;
        first = false;
      } else {
        s.paras.push_back(line);
      }
      start = nl + 1;
    }
    books.push_back(s);
  }
  if (books.size() > (size_t)book::MAX_BOOKS) {
    fprintf(stderr, "책은 %d권까지다\n", book::MAX_BOOKS);
    return 1;
  }
  const int rows = view::rows(f), width = view::textWidth();
  int missing = 0;
  const std::string bin = book::pack(f, books, rows, width, view::INDENT_STEP, &missing);
  if (bin.size() > room) {
    fprintf(stderr, "묶음 %zu 바이트가 칸 %lu 바이트보다 크다. 책을 줄인다.\n", bin.size(), room);
    return 1;
  }
  // 다시 읽어 맞는지 본다
  book::Shelf shelf;
  struct Ctx {
    static bool read(void* c, uint32_t off, void* buf, size_t len) {
      const std::string* s = static_cast<const std::string*>(c);
      if (off > s->size() || len > s->size() - off) return false;
      std::copy(s->begin() + off, s->begin() + off + (long)len, static_cast<char*>(buf));
      return true;
    }
  };
  if (!shelf.open(Ctx::read, (void*)&bin, (uint32_t)bin.size(), rows, width)) {
    fprintf(stderr, "묶은 것을 다시 열지 못했다: %s\n", shelf.error());
    return 1;
  }
  for (int i = 0; i < shelf.count(); ++i) {
    std::vector<book::Line> pg;
    for (int k = 0; k < shelf.pages(i); ++k) {
      if (!shelf.page(i, k, pg)) {
        fprintf(stderr, "%s 의 %d쪽을 읽지 못했다(쪽이 %zu 바이트를 넘었나)\n", shelf.title(i).c_str(), k + 1,
                book::MAX_PAGE_BYTES);
        return 1;
      }
    }
    printf("  %s: %d쪽\n", shelf.title(i).c_str(), shelf.pages(i));
  }
  std::ofstream out(argv[2], std::ios::binary);
  out.write(bin.data(), (std::streamsize)bin.size());
  if (!out) {
    fprintf(stderr, "쓰지 못했다: %s\n", argv[2]);
    return 1;
  }
  printf("묶음 %zu 바이트(칸 %lu), 줄 %d · 폭 %d점, 글꼴에 없어 ? 로 둔 글자 %d개\n", bin.size(), room, rows, width,
         missing);
  return 0;
}
