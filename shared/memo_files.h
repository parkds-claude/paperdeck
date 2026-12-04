#pragma once
//
// memo_files — 폴더 하나의 메모 파일(UTF-8 .txt). POSIX 만 써서 맥에서도 시험한다(test/files_test.cpp).
//   기기에서는 storage 가 /memo(LittleFS)로 하나 만들어 쓴다.
//   이름은 memo_name 규칙(01_회의록.txt)이고, 번호가 열쇠다.
//
//   저장 차례: (1) 제목이 바뀌었으면 옛 파일의 이름을 새 이름으로 바꾼다
//              (2) 임시 파일에 새 글을 쓴다 (3) 임시 파일 이름을 새 이름으로 바꾼다(한 번에 갈아 끼움).
//   어느 사이에 꺼져도 한 번호에 파일이 둘 생기지 않고, 앞 글이나 새 글 하나는 남는다.
//   (1) 뒤에 꺼지면 이름과 글이 맞지 않는다. 켤 때 normalize() 가 바로잡는다.
//
#include <string>
#include <utility>
#include <vector>

namespace memofiles {

struct Fix {
  int renamed = 0;     // 이름을 바로잡은 파일 수
  int duplicates = 0;  // 한 번호에 파일이 둘 이상이라 건드리지 않은 번호 수
  int failed = 0;      // 읽거나 이름을 바꾸지 못한 파일 수
  int tempRemoved = 0;  // 저장 도중 꺼져 남은 임시 파일(0001.tmp)을 지운 수
};

class Folder {
 public:
  explicit Folder(const std::string& dir);

  std::vector<int> list() const;            // 있는 번호(오름차순, 중복 없음)
  std::string nameOf(int n) const;          // 그 번호의 파일 이름("" = 없음)
  bool exists(int n) const;
  // 없거나 못 읽으면 false(out 은 그대로일 수 있다).
  // limit(바이트, 0 = 끝까지)를 주면 앞 limit 바이트만 읽고, 더 있었으면 *cut 을 켠다.
  // 잘린 글을 저장하면 뒤가 사라진다. cut 이면 읽기만 한다.
  bool load(int n, std::string& out, size_t limit = 0, bool* cut = nullptr) const;
  bool save(int n, const std::string& utf8);
  Fix normalize();  // 켤 때 한 번: 이름을 글의 제목에 맞추고, 남은 임시 파일을 지운다

 private:
  std::string dir_;

  std::string pathOf(const std::string& name) const;
  std::vector<std::pair<int, std::string> > scan() const;  // (번호, 이름), 이름순
};

}  // namespace memofiles
