#pragma once
//
// clock_text — 시각을 글로 바꾼다. ESP 머리 파일이 없다(맥에서 시험).
//   - 기기에는 시계 값이 없다. 메모 앱 서버의 HTTP 답 머리말(Date)에서 시각을 받는다.
//   - 시각은 UTC 초(1970-01-01 부터)로 다룬다. 글로 바꿀 때 한국 시각(UTC+9)으로 바꾼다.
//
#include <cstdint>
#include <string>

namespace clocktext {

const int64_t KST_OFFSET = 9 * 3600;
const int64_t VALID_FROM = 1767225600;  // 2026-01-01 00:00 UTC. 이보다 앞이면 시계를 맞추지 않은 것이다

inline bool valid(int64_t utc) { return utc >= VALID_FROM; }

// 달력 → UTC 초. 범위를 벗어난 값(13월 등)은 살피지 않는다.
int64_t fromCivil(int year, int month, int day, int hour, int minute, int second);
// UTC 초 → 달력(시간대 없이 그대로).
void toCivil(int64_t t, int* year, int* month, int* day, int* hour, int* minute, int* second);

// "Thu, 03 Dec 2026 04:42:10 GMT" → UTC 초. 꼴이 다르면 false.
bool parseHttpDate(const std::string& s, int64_t* utc);

std::string dateOf(int64_t utc);  // 한국 날짜 2026-12-03
std::string hhmm(int64_t utc);    // 한국 시각 13:42

// 맨 위 제목 줄의 뒤 글: (저장 13:42) · (저장 시각 모름) · (시계 없음)
// now: 지금 시각(시계를 맞췄는지 본다). savedAt: 이 메모를 저장한 시각.
std::string savedLabel(int64_t now, int64_t savedAt);

}  // namespace clocktext
