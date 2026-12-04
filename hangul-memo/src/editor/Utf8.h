#pragma once
//
// Utf8 — 파일(UTF-8)과 편집 버퍼(유니코드 코드 포인트) 사이를 바꾼다.
// 깨진 바이트는 U+FFFD 로 바꾸고 계속 읽는다(파일을 열다 멈추지 않는다).
//
#include <cstdint>
#include <string>
#include <vector>

namespace editor {

// 한 글자씩 읽는다. 통째로 바꾸면 글자 수만큼(4바이트씩) 메모리가 더 든다.
// 큰 파일을 한도까지만 읽을 때 쓴다(X4 는 PSRAM 이 없다, 2026-12-03). 머리표(BOM)는 건너뛴다.
class Utf8Reader {
 public:
  explicit Utf8Reader(const std::string& s);
  Utf8Reader(std::string&&) = delete;  // 글을 붙잡아 둔다. 임시 글("abc")로는 만들지 못하게
  bool done() const { return i_ >= s_.size(); }
  uint32_t next();      // 다음 글자. 깨진 바이트는 U+FFFD. done() 이면 0
  int peekByte() const;  // 다음 바이트(0..255). 끝이면 -1

 private:
  const std::string& s_;
  size_t i_;
};

std::vector<uint32_t> decodeUtf8(const std::string& s);
std::string encodeUtf8(const std::vector<uint32_t>& cps);
void appendUtf8(std::string& out, uint32_t cp);

}  // namespace editor
