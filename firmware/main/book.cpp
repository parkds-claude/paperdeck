#include "book.h"

#include <cstring>

namespace book {

namespace {

const char MAGIC[4] = {'X', '4', 'B', 'K'};
const uint16_t VERSION = 1;
const size_t HEAD_BYTES = 16;
const size_t ENTRY_BYTES = 96;
const uint32_t MAX_PAGES = 1000000;

uint16_t get16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
uint32_t get32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
void put16(std::string& s, uint16_t v) {
  s += (char)(v & 0xFF);
  s += (char)(v >> 8);
}
void put32(std::string& s, uint32_t v) {
  for (int i = 0; i < 4; ++i) s += (char)((v >> (8 * i)) & 0xFF);
}
void set32(std::string& s, size_t at, uint32_t v) {
  for (int i = 0; i < 4; ++i) s[at + (size_t)i] = (char)((v >> (8 * i)) & 0xFF);
}

// UTF-8 한 글자를 읽는다. 잘못된 바이트는 U+FFFD 로 읽고 한 바이트 넘어간다.
uint32_t nextCp(const std::string& s, size_t& i) {
  const uint8_t c = (uint8_t)s[i];
  if (c < 0x80) {
    ++i;
    return c;
  }
  const int n = (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : 0;
  if (n == 0 || i + (size_t)n >= s.size()) {
    ++i;
    return 0xFFFD;
  }
  uint32_t cp = c & (0x3F >> n);
  for (int k = 1; k <= n; ++k) {
    const uint8_t b = (uint8_t)s[i + (size_t)k];
    if ((b & 0xC0) != 0x80) {
      ++i;
      return 0xFFFD;
    }
    cp = (cp << 6) | (b & 0x3F);
  }
  i += (size_t)n + 1;
  return cp;
}

void appendCp(std::string& s, uint32_t cp) {
  if (cp < 0x80) {
    s += (char)cp;
  } else if (cp < 0x800) {
    s += (char)(0xC0 | (cp >> 6));
    s += (char)(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    s += (char)(0xE0 | (cp >> 12));
    s += (char)(0x80 | ((cp >> 6) & 0x3F));
    s += (char)(0x80 | (cp & 0x3F));
  } else {
    s += (char)(0xF0 | (cp >> 18));
    s += (char)(0x80 | ((cp >> 12) & 0x3F));
    s += (char)(0x80 | ((cp >> 6) & 0x3F));
    s += (char)(0x80 | (cp & 0x3F));
  }
}

std::vector<uint32_t> decode(const std::string& s) {
  std::vector<uint32_t> out;
  for (size_t i = 0; i < s.size();) out.push_back(nextCp(s, i));
  return out;
}

std::string encode(const std::vector<uint32_t>& cps, size_t from, size_t to) {
  std::string s;
  for (size_t i = from; i < to; ++i) appendCp(s, cps[i]);
  return s;
}

// 글꼴에 없을 때 쓸 비슷한 글자. 없으면 nullptr.
const char* lookAlike(uint32_t cp) {
  switch (cp) {
    case 0x2018: case 0x2019: case 0x201A: case 0x2032: return "'";
    case 0x201C: case 0x201D: case 0x201E: case 0x2033: return "\"";
    case 0x2026: return "...";
    case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2014: case 0x2015: case 0x2212: return "-";
    case 0x00A0: case 0x2002: case 0x2003: case 0x2009: case 0x200A: case 0x3000: return " ";
    case 0x200B: case 0x200C: case 0x200D: case 0xFEFF: return "";
    default: return nullptr;
  }
}

std::string pageText(const std::vector<Line>& lines) {
  std::string s;
  for (size_t i = 0; i < lines.size(); ++i) {
    if (i) s += '\n';
    if (lines[i].hang) s += '\t';
    s += lines[i].text;
  }
  return s;
}

}  // namespace

bool Shelf::open(ReadFn read, void* ctx, uint32_t size, int rows, int width) {
  books_.clear();
  read_ = read;
  ctx_ = ctx;
  rows_ = rows;
  uint8_t head[HEAD_BYTES];
  if (size < HEAD_BYTES || !read(ctx, 0, head, sizeof(head))) {
    error_ = "책 칸을 읽지 못함";
    return false;
  }
  if (memcmp(head, MAGIC, 4) != 0 || get16(head + 4) != VERSION) {
    error_ = "책이 없음";
    return false;
  }
  const uint16_t n = get16(head + 6);
  if (n == 0 || n > MAX_BOOKS || HEAD_BYTES + n * ENTRY_BYTES > size) {
    error_ = "책 표가 맞지 않음";
    return false;
  }
  if (get16(head + 8) != rows || get16(head + 10) != width) {
    error_ = "글꼴이 바뀜, 책을 다시 넣어야 함";
    return false;
  }
  std::vector<Entry> list;
  for (uint16_t i = 0; i < n; ++i) {
    uint8_t e[ENTRY_BYTES];
    if (!read(ctx, (uint32_t)(HEAD_BYTES + i * ENTRY_BYTES), e, sizeof(e))) {
      error_ = "책 칸을 읽지 못함";
      return false;
    }
    Entry b;
    b.title.assign((const char*)e, strnlen((const char*)e, TITLE_BYTES));
    b.table = get32(e + TITLE_BYTES);
    b.pages = get32(e + TITLE_BYTES + 4);
    b.text = get32(e + TITLE_BYTES + 8);
    b.textLen = get32(e + TITLE_BYTES + 12);
    const uint64_t tableEnd = (uint64_t)b.table + ((uint64_t)b.pages + 1) * 4;
    uint8_t first[4], last[4];
    if (b.pages == 0 || b.pages > MAX_PAGES || b.table < HEAD_BYTES + n * ENTRY_BYTES || tableEnd > size ||
        (uint64_t)b.text + b.textLen > size || !read(ctx, b.table, first, 4) ||
        !read(ctx, b.table + b.pages * 4, last, 4) || get32(first) != 0 || get32(last) != b.textLen) {
      error_ = "책 표가 맞지 않음";
      return false;
    }
    list.push_back(b);
  }
  books_.swap(list);
  error_ = "";
  return true;
}

bool Shelf::page(int i, int k, std::vector<Line>& out) const {
  out.clear();
  if (i < 0 || i >= count() || k < 0 || (uint32_t)k >= books_[(size_t)i].pages) return false;
  const Entry& b = books_[(size_t)i];
  uint8_t at[8];
  if (!read_(ctx_, b.table + (uint32_t)k * 4, at, sizeof(at))) return false;
  const uint32_t a = get32(at), z = get32(at + 4);
  if (a > z || z > b.textLen || z - a > MAX_PAGE_BYTES) return false;
  std::string s(z - a, '\0');
  if (z > a && !read_(ctx_, b.text + a, &s[0], s.size())) return false;
  size_t start = 0;
  for (;;) {
    const size_t nl = s.find('\n', start);
    const size_t end = nl == std::string::npos ? s.size() : nl;
    Line l;
    l.hang = end > start && s[start] == '\t';
    l.text = s.substr(start + (l.hang ? 1 : 0), end - start - (l.hang ? 1 : 0));
    if ((int)out.size() < rows_) out.push_back(l);
    if (nl == std::string::npos) break;
    start = nl + 1;
  }
  return true;
}

std::string normalize(const font::BitmapFont& f, const std::string& utf8, int* missing) {
  std::string out;
  for (size_t i = 0; i < utf8.size();) {
    uint32_t cp = nextCp(utf8, i);
    if (cp < 0x20 || cp == 0x7F) cp = ' ';
    if (f.has(cp)) {
      appendCp(out, cp);
      continue;
    }
    const char* alt = lookAlike(cp);
    if (alt) {
      out += alt;
    } else {
      out += '?';
      if (missing) ++*missing;
    }
  }
  return out;
}

std::vector<Line> wrap(const font::BitmapFont& f, const std::string& para, int width, int hang) {
  std::vector<Line> out;
  const std::vector<uint32_t> cps = decode(para);
  const int space = f.advance(' ');
  std::vector<uint32_t> line;
  int lineW = 0;
  auto limit = [&]() { return out.empty() ? width : width - hang; };
  auto flush = [&]() {
    Line l;
    l.text = encode(line, 0, line.size());
    l.hang = !out.empty();
    out.push_back(l);
    line.clear();
    lineW = 0;
  };
  size_t i = 0;
  while (i < cps.size()) {
    if (cps[i] == ' ') {
      ++i;
      continue;
    }
    size_t j = i;
    int wordW = 0;
    while (j < cps.size() && cps[j] != ' ') wordW += f.advance(cps[j++]);
    if (!line.empty() && lineW + space + wordW <= limit()) {
      line.push_back(' ');
      line.insert(line.end(), cps.begin() + (long)i, cps.begin() + (long)j);
      lineW += space + wordW;
    } else {
      if (!line.empty()) flush();
      // 새 줄에서 시작. 한 줄에 들지 않으면 글자에서 자른다.
      for (size_t k = i; k < j; ++k) {
        const int w = f.advance(cps[k]);
        if (!line.empty() && lineW + w > limit()) flush();
        line.push_back(cps[k]);
        lineW += w;
      }
    }
    i = j;
  }
  if (!line.empty() || out.empty()) flush();
  return out;
}

std::string pack(const font::BitmapFont& f, const std::vector<Source>& books, int rows, int width, int hang,
                 int* missing) {
  // 책마다 쪽을 만든다
  std::vector<std::vector<std::string> > pagesOf(books.size());
  for (size_t b = 0; b < books.size(); ++b) {
    std::vector<std::string>& pages = pagesOf[b];
    std::vector<Line> cur;
    auto flush = [&]() {
      if (!cur.empty()) pages.push_back(pageText(cur));
      cur.clear();
    };
    auto add = [&](const Line& l) {
      if (cur.empty() && l.text.empty()) return;  // 쪽 맨 위의 빈 줄은 버린다
      cur.push_back(l);
      if ((int)cur.size() >= rows) flush();
    };
    for (const std::string& raw : books[b].paras) {
      const bool heading = raw.compare(0, 2, "# ") == 0;
      const std::string text = normalize(f, heading ? raw.substr(2) : raw, missing);
      if (heading) flush();
      for (const Line& l : wrap(f, text, width, hang)) add(l);
      if (heading && !cur.empty()) {
        Line blank;
        blank.hang = false;
        cur.push_back(blank);
        if ((int)cur.size() >= rows) flush();
      }
    }
    flush();
    if (pages.empty()) pages.push_back(std::string());
  }

  std::string out(MAGIC, 4);
  put16(out, VERSION);
  put16(out, (uint16_t)books.size());
  put16(out, (uint16_t)rows);
  put16(out, (uint16_t)width);
  put32(out, 0);
  const size_t entries = out.size();
  out.append(books.size() * ENTRY_BYTES, '\0');
  for (size_t b = 0; b < books.size(); ++b) {
    const std::vector<std::string>& pages = pagesOf[b];
    // 제목: 80바이트 안, UTF-8 글자 가운데서 자르지 않는다(끝에 0 하나는 남긴다)
    std::string title = books[b].title;
    if (title.size() > (size_t)TITLE_BYTES - 1) {
      size_t cut = TITLE_BYTES - 1;
      while (cut > 0 && ((uint8_t)title[cut] & 0xC0) == 0x80) --cut;
      title.resize(cut);
    }
    const size_t e = entries + b * ENTRY_BYTES;
    memcpy(&out[e], title.data(), title.size());
    const uint32_t table = (uint32_t)out.size();
    uint32_t at = 0;
    put32(out, 0);
    for (const std::string& p : pages) {
      at += (uint32_t)p.size();
      put32(out, at);
    }
    const uint32_t text = (uint32_t)out.size();
    for (const std::string& p : pages) out += p;
    set32(out, e + TITLE_BYTES, table);
    set32(out, e + TITLE_BYTES + 4, (uint32_t)pages.size());
    set32(out, e + TITLE_BYTES + 8, text);
    set32(out, e + TITLE_BYTES + 12, at);
  }
  return out;
}

}  // namespace book
