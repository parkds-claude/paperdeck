#include "kb_report.h"

#include <cstring>

namespace kbreport {

bool decode(const uint8_t* data, size_t len, uint8_t& mod, uint8_t keys[6]) {
  if (!data || len < 2) return false;
  mod = data[0];
  memset(keys, 0, 6);
  if (len >= 8) {
    memcpy(keys, data + 2, 6);  // [수정 키, 예약, 키 6칸]
    return true;
  }
  memcpy(keys, data + 1, len - 1);  // [수정 키, 키 …]
  return true;
}

}  // namespace kbreport
