#include "HangulAutomaton.h"

namespace hangul {

// ── 자모 인덱스 체계 (유니코드 한글 음절 조합 공식 기준) ──────────────
// 음절 = 0xAC00 + (cho*21 + jung)*28 + jong
//
// 초성(19): ㄱㄲㄴㄷㄸㄹㅁㅂㅃㅅㅆㅇㅈㅉㅊㅋㅌㅍㅎ      (index 0..18)
// 중성(21): ㅏㅐㅑㅒㅓㅔㅕㅖㅗㅘㅙㅚㅛㅜㅝㅞㅟㅠㅡㅢㅣ  (index 0..20)
// 종성(28): (없음)ㄱㄲㄳㄴㄵㄶㄷㄹㄺㄻㄼㄽㄾㄿㅀㅁㅂㅄㅅㅆㅇㅈㅊㅋㅌㅍㅎ (index 0..27)

namespace {

constexpr int NONE = -1;

// 입력 자모의 종류
enum Kind { K_NONE, K_CONS, K_VOWEL };

struct Jamo {
  Kind kind = K_NONE;
  int  cho  = NONE;  // 자음일 때 초성 인덱스
  int  jong = 0;     // 자음일 때 단독 종성 인덱스(0=종성 불가: ㄸㅃㅉ)
  int  jung = NONE;  // 모음일 때 중성 인덱스
};

Jamo cons(int cho, int jong) {
  Jamo j;
  j.kind = K_CONS;
  j.cho = cho;
  j.jong = jong;
  return j;
}

Jamo vowel(int jung) {
  Jamo j;
  j.kind = K_VOWEL;
  j.jung = jung;
  return j;
}

// 두벌식 ASCII → 자모.
// 정적 표 대신 switch 로 쓴다. 처음 부를 때 만드는 표가 없어서, 두 코어 · 여러 작업에서
// 동시에 불러도 안전하다(Arduino-ESP32 는 -fno-threadsafe-statics 로 빌드할 수 있다).
Jamo dubeolsik(char c) {
  switch (c) {  // Shift 로 치는 자모
    case 'R': return cons(1, 2);    // ㄲ
    case 'E': return cons(4, 0);    // ㄸ  (종성 불가)
    case 'Q': return cons(8, 0);    // ㅃ  (종성 불가)
    case 'T': return cons(10, 20);  // ㅆ
    case 'W': return cons(13, 0);   // ㅉ  (종성 불가)
    case 'O': return vowel(3);      // ㅒ
    case 'P': return vowel(7);      // ㅖ
    default: break;
  }
  // Shift 짝이 없는 글쇠의 대문자는 소문자와 같은 자모다(macOS · Windows 두벌식과 같다).
  // 예: ㅆ(T) 을 친 뒤 Shift 를 덜 뗀 채 K 를 쳐도 ㅏ 가 된다.
  if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
  switch (c) {
    // 자음: (초성, 단독 종성)
    case 'r': return cons(0, 1);    // ㄱ
    case 's': return cons(2, 4);    // ㄴ
    case 'e': return cons(3, 7);    // ㄷ
    case 'f': return cons(5, 8);    // ㄹ
    case 'a': return cons(6, 16);   // ㅁ
    case 'q': return cons(7, 17);   // ㅂ
    case 't': return cons(9, 19);   // ㅅ
    case 'd': return cons(11, 21);  // ㅇ
    case 'w': return cons(12, 22);  // ㅈ
    case 'c': return cons(14, 23);  // ㅊ
    case 'z': return cons(15, 24);  // ㅋ
    case 'x': return cons(16, 25);  // ㅌ
    case 'v': return cons(17, 26);  // ㅍ
    case 'g': return cons(18, 27);  // ㅎ
    // 모음: 중성
    case 'k': return vowel(0);   // ㅏ
    case 'o': return vowel(1);   // ㅐ
    case 'i': return vowel(2);   // ㅑ
    case 'j': return vowel(4);   // ㅓ
    case 'p': return vowel(5);   // ㅔ
    case 'u': return vowel(6);   // ㅕ
    case 'h': return vowel(8);   // ㅗ
    case 'y': return vowel(12);  // ㅛ
    case 'n': return vowel(13);  // ㅜ
    case 'b': return vowel(17);  // ㅠ
    case 'm': return vowel(18);  // ㅡ
    case 'l': return vowel(20);  // ㅣ
    default: return Jamo();
  }
}

// 겹받침 결합: (기존 종성, 더해질 자음의 단독 종성) → 겹받침 종성. 0=결합 불가.
int combineJong(int base, int add) {
  if (base == 1  && add == 19) return 3;   // ㄱ+ㅅ=ㄳ
  if (base == 4  && add == 22) return 5;   // ㄴ+ㅈ=ㄵ
  if (base == 4  && add == 27) return 6;   // ㄴ+ㅎ=ㄶ
  if (base == 8  && add == 1)  return 9;   // ㄹ+ㄱ=ㄺ
  if (base == 8  && add == 16) return 10;  // ㄹ+ㅁ=ㄻ
  if (base == 8  && add == 17) return 11;  // ㄹ+ㅂ=ㄼ
  if (base == 8  && add == 19) return 12;  // ㄹ+ㅅ=ㄽ
  if (base == 8  && add == 25) return 13;  // ㄹ+ㅌ=ㄾ
  if (base == 8  && add == 26) return 14;  // ㄹ+ㅍ=ㄿ
  if (base == 8  && add == 27) return 15;  // ㄹ+ㅎ=ㅀ
  if (base == 17 && add == 19) return 18;  // ㅂ+ㅅ=ㅄ
  return 0;
}

// 겹받침 분해(받침 도둑질/백스페이스): 겹받침 → (남는 단독 종성, 떨어져 나갈 자음의 초성).
// 단독 종성이면 remain=0, steal=그 자음의 초성. 결과 steal<0 이면 초성으로 못 씀(없음).
struct SplitJong { int remain; int steal; };

// 단독 종성 인덱스 → 초성 인덱스 (초성으로 쓸 수 없으면 -1)
int jongToCho(int jong) {
  switch (jong) {
    case 1:  return 0;   // ㄱ
    case 2:  return 1;   // ㄲ
    case 4:  return 2;   // ㄴ
    case 7:  return 3;   // ㄷ
    case 8:  return 5;   // ㄹ
    case 16: return 6;   // ㅁ
    case 17: return 7;   // ㅂ
    case 19: return 9;   // ㅅ
    case 20: return 10;  // ㅆ
    case 21: return 11;  // ㅇ
    case 22: return 12;  // ㅈ
    case 23: return 14;  // ㅊ
    case 24: return 15;  // ㅋ
    case 25: return 16;  // ㅌ
    case 26: return 17;  // ㅍ
    case 27: return 18;  // ㅎ
    default: return -1;
  }
}

SplitJong splitJong(int jong) {
  switch (jong) {
    case 3:  return {1, 9};   // ㄳ → ㄱ + ㅅ(cho9)
    case 5:  return {4, 12};  // ㄵ → ㄴ + ㅈ(cho12)
    case 6:  return {4, 18};  // ㄶ → ㄴ + ㅎ(cho18)
    case 9:  return {8, 0};   // ㄺ → ㄹ + ㄱ(cho0)
    case 10: return {8, 6};   // ㄻ → ㄹ + ㅁ(cho6)
    case 11: return {8, 7};   // ㄼ → ㄹ + ㅂ(cho7)
    case 12: return {8, 9};   // ㄽ → ㄹ + ㅅ(cho9)
    case 13: return {8, 16};  // ㄾ → ㄹ + ㅌ(cho16)
    case 14: return {8, 17};  // ㄿ → ㄹ + ㅍ(cho17)
    case 15: return {8, 18};  // ㅀ → ㄹ + ㅎ(cho18)
    case 18: return {17, 9};  // ㅄ → ㅂ + ㅅ(cho9)
    default: return {0, jongToCho(jong)};  // 단독 종성: 남김 없음, 그 자음을 초성으로
  }
}

// 겹모음 결합: (기존 중성, 더해질 중성) → 겹모음 중성. -1=결합 불가.
int combineJung(int base, int add) {
  if (base == 8  && add == 0)  return 9;   // ㅗ+ㅏ=ㅘ
  if (base == 8  && add == 1)  return 10;  // ㅗ+ㅐ=ㅙ
  if (base == 8  && add == 20) return 11;  // ㅗ+ㅣ=ㅚ
  if (base == 13 && add == 4)  return 14;  // ㅜ+ㅓ=ㅝ
  if (base == 13 && add == 5)  return 15;  // ㅜ+ㅔ=ㅞ
  if (base == 13 && add == 20) return 16;  // ㅜ+ㅣ=ㅟ
  if (base == 18 && add == 20) return 19;  // ㅡ+ㅣ=ㅢ
  return -1;
}

// 겹모음 분해(백스페이스): 겹모음 → 첫 중성. 단모음이면 -1.
int splitJung(int jung) {
  switch (jung) {
    case 9: case 10: case 11: return 8;   // ㅘㅙㅚ → ㅗ
    case 14: case 15: case 16: return 13; // ㅝㅞㅟ → ㅜ
    case 19: return 18;                   // ㅢ → ㅡ
    default: return -1;
  }
}

// 미완성 음절용 호환 자모(U+3131..). 초성 인덱스 → 호환 자모 코드포인트.
uint32_t choToCompat(int cho) {
  static const uint32_t T[19] = {
    0x3131, 0x3132, 0x3134, 0x3137, 0x3138, 0x3139, 0x3141, 0x3142, 0x3143,
    0x3145, 0x3146, 0x3147, 0x3148, 0x3149, 0x314A, 0x314B, 0x314C, 0x314D, 0x314E};
  return (cho >= 0 && cho < 19) ? T[cho] : 0;
}
// 종성 인덱스 → 호환 자모 코드포인트(단독 받침 표시용).
uint32_t jongToCompat(int jong) {
  static const uint32_t T[28] = {
    0,      0x3131, 0x3132, 0x3133, 0x3134, 0x3135, 0x3136, 0x3137, 0x3139,
    0x313A, 0x313B, 0x313C, 0x313D, 0x313E, 0x313F, 0x3140, 0x3141, 0x3142,
    0x3144, 0x3145, 0x3146, 0x3147, 0x3148, 0x314A, 0x314B, 0x314C, 0x314D, 0x314E};
  return (jong >= 0 && jong < 28) ? T[jong] : 0;
}
// 중성은 0..20이 U+314F..U+3163과 연속 → 직접 계산.
uint32_t jungToCompat(int jung) {
  return (jung >= 0 && jung < 21) ? (0x314F + jung) : 0;
}

}  // namespace

void HangulAutomaton::reset() {
  cho_ = NONE;
  jung_ = NONE;
  jong_ = 0;
}

uint32_t HangulAutomaton::currentCodepoint() const {
  if (cho_ >= 0 && jung_ >= 0) {
    return 0xAC00 + (uint32_t)((cho_ * 21 + jung_) * 28 + jong_);
  }
  if (cho_ >= 0 && jung_ < 0) return choToCompat(cho_);   // 초성만
  if (cho_ < 0 && jung_ >= 0) return jungToCompat(jung_); // 중성만
  if (cho_ < 0 && jung_ < 0 && jong_ > 0) return jongToCompat(jong_);  // 종성만(희귀)
  return 0;
}

uint32_t HangulAutomaton::startNew(int cho, int jung, int jong) {
  uint32_t committed = currentCodepoint();
  cho_ = cho;
  jung_ = jung;
  jong_ = jong;
  return committed;
}

uint32_t HangulAutomaton::flush() {
  uint32_t cp = currentCodepoint();
  reset();
  return cp;
}

Result HangulAutomaton::input(char ascii) {
  Result r;
  unsigned char uc = (unsigned char)ascii;
  if (uc >= 128) { r.handled = false; return r; }

  const Jamo j = dubeolsik(ascii);
  if (j.kind == K_NONE) {
    r.handled = false;  // 한글 자모 아님 — 에디터가 flush 후 직접 처리
    return r;
  }
  r.handled = true;

  if (j.kind == K_CONS) {
    if (cho_ < 0 && jung_ < 0 && jong_ == 0) {
      // 빈 상태 → 초성 시작
      cho_ = j.cho;
    } else if (jung_ < 0) {
      // 초성만 있는데 또 자음 → 앞 자음(단독) 확정, 새 초성 시작
      r.commit = startNew(j.cho, NONE, 0);
    } else if (cho_ < 0) {
      // 모음만 있는데 자음 → 모음(단독) 확정, 새 초성 시작.
      // 초성 없는 음절에는 받침을 붙일 수 없다(붙이면 받침이 화면에서 사라진다).
      r.commit = startNew(j.cho, NONE, 0);
    } else if (jong_ == 0) {
      // 초성+중성 → 종성으로 (종성 가능하면)
      if (j.jong != 0) {
        jong_ = j.jong;
      } else {
        r.commit = startNew(j.cho, NONE, 0);  // ㄸㅃㅉ는 받침 불가 → 음절 확정
      }
    } else {
      // 초성+중성+종성 → 겹받침 시도
      int merged = combineJong(jong_, j.jong);
      if (merged != 0) {
        jong_ = merged;
      } else {
        r.commit = startNew(j.cho, NONE, 0);  // 결합 불가 → 확정 후 새 초성
      }
    }
    r.composing = currentCodepoint();
    return r;
  }

  // 모음 입력
  if (cho_ < 0 && jung_ < 0) {
    // 빈 상태 → 단독 모음 시작
    jung_ = j.jung;
  } else if (jung_ < 0) {
    // 초성만 → 중성 결합 (가)
    jung_ = j.jung;
  } else if (jong_ == 0) {
    // 초성+중성, 받침 없음 → 겹모음 시도
    int merged = combineJung(jung_, j.jung);
    if (merged >= 0) {
      jung_ = merged;
    } else {
      // 겹모음 불가 → 현재 확정 후 단독 모음 시작
      r.commit = startNew(NONE, j.jung, 0);
    }
  } else {
    // 초성+중성+종성 뒤에 모음 → "받침 도둑질": 종성이 다음 음절 초성으로 이동
    SplitJong sp = splitJong(jong_);
    int stealCho = sp.steal;
    int keepJong = sp.remain;
    // 앞 음절 = (cho_, jung_, keepJong) 확정, 새 음절 = (stealCho, 이 모음)
    int savedCho = cho_, savedJung = jung_;
    cho_ = savedCho;
    jung_ = savedJung;
    jong_ = keepJong;
    r.commit = currentCodepoint();        // 앞 음절 확정
    cho_ = stealCho;                      // 도둑질한 자음이 새 초성
    jung_ = j.jung;
    jong_ = 0;
  }
  r.composing = currentCodepoint();
  return r;
}

bool HangulAutomaton::backspace() {
  if (!isComposing()) return false;
  if (jong_ > 0) {
    // 겹받침이면 첫 받침만 남기고(remain>0), 홑받침이면 제거(remain==0).
    jong_ = splitJong(jong_).remain;
    return true;
  }
  if (jung_ >= 0) {
    int first = splitJung(jung_);  // 겹모음이면 첫 모음만 남김
    jung_ = (first >= 0) ? first : NONE;
    return true;
  }
  if (cho_ >= 0) {
    cho_ = NONE;
    return true;
  }
  return false;
}

int HangulAutomaton::encodeUtf8(uint32_t cp, char out[5]) {
  int n = 0;
  if (cp < 0x80) {
    out[n++] = (char)cp;
  } else if (cp < 0x800) {
    out[n++] = (char)(0xC0 | (cp >> 6));
    out[n++] = (char)(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    out[n++] = (char)(0xE0 | (cp >> 12));
    out[n++] = (char)(0x80 | ((cp >> 6) & 0x3F));
    out[n++] = (char)(0x80 | (cp & 0x3F));
  } else {
    out[n++] = (char)(0xF0 | (cp >> 18));
    out[n++] = (char)(0x80 | ((cp >> 12) & 0x3F));
    out[n++] = (char)(0x80 | ((cp >> 6) & 0x3F));
    out[n++] = (char)(0x80 | (cp & 0x3F));
  }
  out[n] = '\0';
  return n;
}

}  // namespace hangul
