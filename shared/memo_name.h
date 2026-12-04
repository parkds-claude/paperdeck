#pragma once
//
// memo_name — 메모 파일 이름 규칙. ESP 머리 파일 없이 맥에서도 시험한다(test/name_test.cpp).
//   이름: 01_회의록.txt(번호 두 자리 + 첫 줄 첫 단어 5글자). 제목이 없으면 01.txt.
//   번호가 메모의 열쇠다. 제목은 글을 따라 바뀐다.
//   설계: docs/2026-12-03-memo-title-names.md
//
#include <string>

namespace memoname {

const int TITLE_MAX_CHARS = 5;       // 제목 글자 수(유니코드 글자)
const size_t TITLE_SCAN_BYTES = 512;  // 제목은 글의 앞 이만큼만 보고 정한다(켤 때 앞만 읽으려고)

// 첫 줄의 첫 단어(앞 빈칸은 건너뜀). 파일 이름에 못 쓰는 글자 · 제어 문자 · 깨진 UTF-8 은 뺀다.
// 결과는 언제나 온전한 UTF-8 이고 빈칸이 없다. 없으면 "".
std::string titleOf(const std::string& utf8);

// 01_회의록.txt, 제목이 ""이면 01.txt. 100번부터는 세 자리.
std::string fileNameOf(int n, const std::string& title);

// 이름에서 번호를 읽는다: 숫자 1~6자 + (".txt" 또는 "_..." + ".txt"). 아니면 0.
// 옛 꼴 0001.txt 도 1번이다.
int numberOf(const std::string& name);

// 화면에 보일 이름: 끝의 .txt 를 뗀다.
std::string labelOf(const std::string& fileName);

// 영문 대소문자만 다른가(같으면 false). FAT 은 대소문자를 가리지 않아
// "01_A.txt" 와 "01_a.txt" 가 한 파일이다. 이때는 이름 바꾸기를 그대로 부른다.
bool caseOnlyDiffers(const std::string& a, const std::string& b);

// 저장 도중 꺼져 남은 임시 파일 이름인가(0001.tmp 꼴)
bool isTempName(const std::string& name);

}  // namespace memoname
