// 전수 시험: 한글 음절 11,172자를 모두 두벌식으로 쳐서 그대로 나오는지 본다.
//   1. 음절 하나씩
//   2. 음절 + 다음 음절(초성 19개 × 홑모음 · 겹모음) — 받침이 넘어가는 경계
//   3. 무작위 문장(음절 · 공백 · 숫자 · 기호 섞음, 씨앗 고정)
//   4. 백스페이스: 친 순서를 거꾸로 한 자모씩 되돌린다
#include "hangul/HangulAutomaton.h"
#include <cstdio>
#include <cstdint>
#include <string>
#include <vector>

using hangul::HangulAutomaton;
using hangul::Result;

static const char* CHO[19] = {"r", "R", "s", "e", "E", "f", "a", "q", "Q", "t",
                              "T", "d", "w", "W", "c", "z", "x", "v", "g"};
static const char* JUNG[21] = {"k", "o", "i", "O", "j", "p", "u", "P", "h", "hk", "ho",
                               "hl", "y", "n", "nj", "np", "nl", "b", "m", "ml", "l"};
static const char* JONG[28] = {"", "r", "R", "rt", "s", "sw", "sg", "e", "f", "fr",
                               "fa", "fq", "ft", "fx", "fv", "fg", "a", "q", "qt", "t",
                               "T", "d", "w", "c", "z", "x", "v", "g"};

static std::string keysOf(uint32_t syl) {
  uint32_t i = syl - 0xAC00;
  return std::string(CHO[i / (21 * 28)]) + JUNG[(i / 28) % 21] + JONG[i % 28];
}

static void put(std::u32string& out, uint32_t cp) {
  if (cp) out += (char32_t)cp;
}

// 한글 모드에서 키를 친다. 자모가 아닌 키는 조합을 확정하고 그대로 넣는다(편집기 동작).
static std::u32string typeKo(const std::string& keys) {
  HangulAutomaton ime;
  std::u32string out;
  for (char c : keys) {
    Result r = ime.input(c);
    if (!r.handled) {
      put(out, ime.flush());
      out += (char32_t)(unsigned char)c;
      continue;
    }
    put(out, r.commit);
  }
  put(out, ime.flush());
  return out;
}

static std::string u8(const std::u32string& s) {
  std::string o;
  for (char32_t c : s) {
    char b[5];
    HangulAutomaton::encodeUtf8((uint32_t)c, b);
    o += b;
  }
  return o;
}

static long g_cases = 0, g_fail = 0;

static void expect(const std::string& keys, const std::u32string& want, const char* label) {
  ++g_cases;
  std::u32string got = typeKo(keys);
  if (got != want) {
    if (g_fail < 20) {
      printf("FAIL  [%s] \"%s\" -> \"%s\"  기대=\"%s\"\n", label, keys.c_str(),
             u8(got).c_str(), u8(want).c_str());
    }
    ++g_fail;
  }
}

// 고정 씨앗 xorshift (플랫폼마다 같은 수열)
static uint32_t g_seed = 0x12345678u;
static uint32_t rnd() {
  g_seed ^= g_seed << 13;
  g_seed ^= g_seed >> 17;
  g_seed ^= g_seed << 5;
  return g_seed;
}

int main() {
  // 1. 음절 하나씩
  for (uint32_t s = 0xAC00; s <= 0xD7A3; ++s) {
    expect(keysOf(s), std::u32string(1, (char32_t)s), "음절 하나");
  }

  // 2. 경계: 앞 음절(전부) + 뒤 음절(초성 19 × ㅏ, ㅘ, ㅢ+받침ㄺ)
  const uint32_t tails[3] = {0, 9, 19};  // 중성 ㅏ, ㅘ, ㅢ
  for (uint32_t s = 0xAC00; s <= 0xD7A3; ++s) {
    for (int c = 0; c < 19; ++c) {
      for (int t = 0; t < 3; ++t) {
        uint32_t jong = (t == 2) ? 9 : 0;  // 셋째 것은 받침 ㄺ 까지
        uint32_t s2 = 0xAC00 + (uint32_t)((c * 21 + (int)tails[t]) * 28) + jong;
        std::u32string want;
        want += (char32_t)s;
        want += (char32_t)s2;
        expect(keysOf(s) + keysOf(s2), want, "두 음절 경계");
      }
    }
  }

  // 3. 무작위 문장
  const char punct[] = " .,!?0123456789-()'\"\n";
  for (int n = 0; n < 200000; ++n) {
    std::string keys;
    std::u32string want;
    int len = 1 + (int)(rnd() % 12);
    for (int k = 0; k < len; ++k) {
      if (rnd() % 4 == 0) {
        char p = punct[rnd() % (sizeof(punct) - 1)];
        keys += p;
        want += (char32_t)(unsigned char)p;
      } else {
        uint32_t s = 0xAC00 + rnd() % 11172;
        keys += keysOf(s);
        want += (char32_t)s;
      }
    }
    expect(keys, want, "무작위 문장");
  }

  // 4. 백스페이스: 음절마다 친 키를 하나씩 되돌리면 조합 상태가 거꾸로 돌아간다
  long bsFail = 0;
  for (uint32_t s = 0xAC00; s <= 0xD7A3; ++s) {
    std::string keys = keysOf(s);
    HangulAutomaton ime;
    std::vector<uint32_t> states;  // states[i] = i 개 친 뒤의 조합 글자
    states.push_back(0);
    bool committed = false;
    for (char c : keys) {
      Result r = ime.input(c);
      if (r.commit) committed = true;
      states.push_back(ime.composing());
    }
    if (committed) {  // 한 음절 안에서는 확정이 일어나면 안 된다
      ++bsFail;
      continue;
    }
    for (size_t i = keys.size(); i > 0; --i) {
      bool handled = ime.backspace();
      if (!handled || ime.composing() != states[i - 1]) {
        ++bsFail;
        if (bsFail < 10) {
          printf("FAIL  [백스페이스] \"%s\" %zu번째에서 어긋남\n", keys.c_str(), i);
        }
        break;
      }
    }
    if (ime.backspace()) ++bsFail;  // 다 지운 뒤에는 처리하지 않아야 한다
    ++g_cases;
  }
  g_fail += bsFail;

  printf("결과: %ld 경우, FAIL %ld\n", g_cases, g_fail);
  return g_fail ? 1 : 0;
}
