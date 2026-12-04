#include "clock_text.h"

#include <cstdio>
#include <cstring>

namespace clocktext {

namespace {

// 1970-01-01 부터의 날 수(Howard Hinnant 의 days_from_civil).
int64_t daysFromCivil(int64_t y, int m, int d) {
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const int64_t yoe = y - era * 400;
  const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

int monthOf(const char* name) {
  static const char* const NAMES = "JanFebMarAprMayJunJulAugSepOctNovDec";
  for (int i = 0; i < 12; ++i) {
    if (strncmp(name, NAMES + i * 3, 3) == 0) return i + 1;
  }
  return 0;
}

}  // namespace

int64_t fromCivil(int year, int month, int day, int hour, int minute, int second) {
  return daysFromCivil(year, month, day) * 86400 + hour * 3600 + minute * 60 + second;
}

void toCivil(int64_t t, int* year, int* month, int* day, int* hour, int* minute, int* second) {
  int64_t days = t / 86400;
  int64_t rem = t % 86400;
  if (rem < 0) {
    rem += 86400;
    --days;
  }
  days += 719468;
  const int64_t era = (days >= 0 ? days : days - 146096) / 146097;
  const int64_t doe = days - era * 146097;
  const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int64_t mp = (5 * doy + 2) / 153;
  const int m = (int)(mp < 10 ? mp + 3 : mp - 9);
  if (year) *year = (int)(yoe + era * 400 + (m <= 2 ? 1 : 0));
  if (month) *month = m;
  if (day) *day = (int)(doy - (153 * mp + 2) / 5 + 1);
  if (hour) *hour = (int)(rem / 3600);
  if (minute) *minute = (int)(rem % 3600 / 60);
  if (second) *second = (int)(rem % 60);
}

bool parseHttpDate(const std::string& s, int64_t* utc) {
  char wd[4] = {0}, mon[4] = {0}, zone[4] = {0};
  int d = 0, y = 0, h = 0, mi = 0, sec = 0;
  if (sscanf(s.c_str(), "%3[A-Za-z], %2d %3[A-Za-z] %4d %2d:%2d:%2d %3[A-Z]", wd, &d, mon, &y, &h, &mi, &sec, zone) != 8) {
    return false;
  }
  const int m = monthOf(mon);
  if (strcmp(zone, "GMT") != 0 || m == 0) return false;
  if (y < 1970 || y > 2099 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59 || sec < 0 || sec > 60) return false;
  if (utc) *utc = fromCivil(y, m, d, h, mi, sec);
  return true;
}

std::string dateOf(int64_t utc) {
  int y, m, d;
  toCivil(utc + KST_OFFSET, &y, &m, &d, nullptr, nullptr, nullptr);
  char buf[32];
  snprintf(buf, sizeof(buf), "%04d-%02d-%02d", y, m, d);
  return buf;
}

std::string hhmm(int64_t utc) {
  int h, mi;
  toCivil(utc + KST_OFFSET, nullptr, nullptr, nullptr, &h, &mi, nullptr);
  char buf[16];
  snprintf(buf, sizeof(buf), "%02d:%02d", h, mi);
  return buf;
}

std::string savedLabel(int64_t now, int64_t savedAt) {
  if (!valid(now)) return "(시계 없음)";
  if (!valid(savedAt)) return "(저장 시각 모름)";
  return "(저장 " + hhmm(savedAt) + ")";
}

}  // namespace clocktext
