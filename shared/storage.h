#pragma once
//
// storage — 메모 파일(UTF-8 .txt)을 PaperDIY 내부 플래시(LittleFS, 약 9.9MB)에 둔다.
// 이 파일은 칸 붙이기 · 마지막 메모 기억(NVS) · 남은 칸을 맡는다. 파일 일은 memo_files 가 한다.
// 파일 이름은 /memo/01_회의록.txt 꼴(번호 + 첫 줄 첫 단어 5글자, memo_name). 번호가 열쇠다.
// 저장은 임시 파일에 쓴 뒤 이름을 바꾼다(쓰다가 전원이 꺼져도 앞 내용이 남는다).
//
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "esp_err.h"
#include "memo_files.h"

namespace store {

// 저장 칸을 붙인다. 한 번도 쓰지 않은 칸(모두 0xFF)일 때만 새로 만든다.
// 그 밖의 실패는 포맷하지 않고 오류를 돌려준다(메모를 지우지 않으려고). 새로 만들려면 format().
esp_err_t mount();
esp_err_t format();        // 저장 칸을 지우고 새로 만든다(메모가 모두 사라진다)
bool exists(int n);        // 그 번호의 파일이 있는가
std::vector<int> list();  // 있는 파일 번호(오름차순)
// limit(바이트, 0 = 끝까지)를 넘는 파일은 앞만 읽고 *cut 을 켠다(memofiles::Folder::load).
bool load(int n, std::string& out, size_t limit = 0, bool* cut = nullptr);
bool save(int n, const std::string& utf8);  // 제목이 바뀌면 이름도 바꾼다
int64_t savedAt(int n);   // 그 파일을 마지막에 쓴 시각(UTC 초). 없으면 0. 시계를 맞추기 전에 쓴 파일은 작은 값이다
std::string nameOf(int n);  // 그 번호의 파일 이름(01_회의록.txt), 없으면 ""
// 켤 때 한 번: 이름이 글과 맞지 않는 파일(옛 0001.txt 꼴, 저장 중 꺼진 것)을 바로잡는다.
memofiles::Fix normalize();
const memofiles::Folder& folder();  // 전송 모드가 카드에 복사할 때 쓴다
int newNumber();          // 가장 큰 번호 + 1(없으면 1)
int lastOpened();         // 마지막에 연 번호(없으면 0)
void setLastOpened(int n);
size_t freeBytes();

}  // namespace store
