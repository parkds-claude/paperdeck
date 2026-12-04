#include "hidmap.h"

namespace hidmap {

namespace {

const int PUSH_MAX = 4;  // Global Push 깊이. 넘는 Push 는 무시하고, 짝이 없는 Pop 도 무시한다

struct Globals {
  uint32_t usagePage;
  uint8_t reportId;
};

void add(Keyboards& k, uint8_t id) {
  if (has(k, id) || k.count >= MAX_IDS) return;
  k.ids[k.count++] = id;
}

}  // namespace

Keyboards keyboardInputs(const uint8_t* map, size_t len) {
  Keyboards k;
  k.count = 0;
  if (!map) return k;

  Globals g = {0, 0};
  Globals saved[PUSH_MAX];
  int pushed = 0;
  bool haveUsage = false;  // 이 Main 항목 앞의 첫 Usage
  uint32_t usage = 0;      // 4바이트 Usage 는 위 16비트가 쪽이다
  bool extended = false;
  int depth = 0;           // 지금 묶음 깊이
  int kbDepth = -1;        // 키보드 묶음을 연 깊이(-1 = 키보드 밖)

  size_t i = 0;
  while (i < len) {
    const uint8_t b = map[i];
    if (b == 0xFE) {  // 긴 항목: [FE, 크기, 꼬리표, 자료…]
      if (i + 1 >= len) break;
      i += 3 + (size_t)map[i + 1];
      continue;
    }
    const size_t size = (b & 3) == 3 ? 4 : (b & 3);
    if (i + 1 + size > len) break;  // 잘린 항목
    uint32_t data = 0;
    for (size_t j = 0; j < size; ++j) data |= (uint32_t)map[i + 1 + j] << (8 * j);
    const int type = (b >> 2) & 3, tag = b >> 4;
    i += 1 + size;

    if (type == 1) {  // Global
      if (tag == 0) g.usagePage = data;
      else if (tag == 8) g.reportId = (uint8_t)data;
      else if (tag == 10 && pushed < PUSH_MAX) saved[pushed++] = g;
      else if (tag == 11 && pushed > 0) g = saved[--pushed];
    } else if (type == 2) {  // Local
      if (tag == 0 && !haveUsage) {
        haveUsage = true;
        usage = data;
        extended = size == 4;
      }
    } else if (type == 0) {  // Main
      if (tag == 10) {  // Collection
        const uint32_t page = extended ? usage >> 16 : g.usagePage;
        const uint32_t id = extended ? (usage & 0xFFFF) : usage;
        const bool app = data == 1;
        if (kbDepth < 0 && app && haveUsage && page == 0x01 && (id == 0x06 || id == 0x07)) kbDepth = depth;
        ++depth;
      } else if (tag == 12) {  // End Collection
        if (depth > 0) --depth;
        if (depth == kbDepth) kbDepth = -1;
      } else if (tag == 8 && kbDepth >= 0) {  // Input
        add(k, g.reportId);
      }
      haveUsage = false;  // Main 항목 뒤에는 Local 을 비운다
      extended = false;
    }
  }
  return k;
}

bool has(const Keyboards& k, uint8_t id) {
  for (int i = 0; i < k.count; ++i)
    if (k.ids[i] == id) return true;
  return false;
}

}  // namespace hidmap
