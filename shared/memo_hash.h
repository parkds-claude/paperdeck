#pragma once
//
// memo_hash — 메모 글의 지문(FNV-1a 32비트). 카드 확인 파일(card_copy)과 보낸 기록(sync_plan)이 같이 쓴다.
// 바뀌었는지 보는 데만 쓴다(보안 용도 아님).
//
#include <cstdint>
#include <string>

namespace memohash {

inline uint32_t fnv1a(const std::string& s) {
  uint32_t h = 2166136261u;
  for (unsigned char c : s) h = (h ^ c) * 16777619u;
  return h;
}

}  // namespace memohash
