#pragma once
//
// HangulAutomaton — 두벌식(KS X 5002) 한글 입력 오토마타
//
// 목적: 키보드가 보내는 ASCII 글쇠(예: 'r','k')를 받아
//       한글 음절(U+AC00..U+D7A3)로 실시간 조합한다.
//
// 출처: ~/xteink-ebook/src/hangul (X4 이북 리더용, 2026-06). 2026-12-02 에 복사해 고쳤다.
//   고침 1: Shift 짝이 없는 대문자(A, K, J …)도 소문자와 같은 자모로 친다. 전에는 영문이 들어갔다(TK → ㅆK).
//   고침 2: 모음만 친 뒤 자음을 치면 그 자음이 사라졌다(ㅏ+ㄱ+빈칸 → ㅏ). 이제 모음을 확정하고 자음을 새로 시작한다.
//   시험: test/hangul_test.cpp(42개), test/hangul_roundtrip_test.cpp(음절 11,172자 전수 · 경계 · 무작위 · 지우기).
//
// 설계 결정 (CLAUDE.md 결정 외화 규칙):
//   D1: 하드웨어/프레임워크 완전 독립. <Arduino.h>·NimBLE 의존 0 → 맥에서 g++로
//       단위테스트 가능. 이유: 조합 로직은 순수 결정론이라 ESP32 없이 검증해야
//       벽돌화 위험 없이 정확성을 확보. 비용: 에디터 배선은 별도 얇은 어댑터 필요.
//       탈출구: 헤더+cpp 2파일이라 통째 삭제하면 원복.
//   D2: 출력은 "확정(commit) 코드포인트 + 조합중(composing) 코드포인트"의 2채널.
//       에디터는 composing을 커서 위치에 미리보기로 그리고, commit이 오면 확정 삽입.
//       이유: 한글은 다음 자모가 와야 종성/겹받침이 결정됨(가→각→가...). 비용: 에디터가
//       조합영역 1글자를 추적해야 함. 탈출구: flush()로 언제든 강제 확정.
//   D3: 미완성 음절(자음만/모음만)은 호환 자모(U+3131..U+3163)로 표현.
//
#include <cstdint>

namespace hangul {

// 한 번의 키 입력에 대한 오토마타 결과.
struct Result {
  bool     handled   = false;  // true=한글 자모로 소비됨, false=한글키 아님(에디터가 직접 처리)
  uint32_t commit    = 0;      // 이 입력으로 확정된 코드포인트 (0=없음). 에디터가 버퍼에 삽입.
  uint32_t composing = 0;      // 현재 조합중인 라이브 코드포인트 (0=조합 없음). 미리보기용.
};

class HangulAutomaton {
 public:
  HangulAutomaton() { reset(); }

  // ASCII 키 1개를 한글 모드로 입력. 두벌식 매핑에 따라 조합.
  Result input(char ascii);

  // 조합중이던 음절을 강제 확정하고 상태 초기화.
  // 반환: 확정된 코드포인트 (없으면 0). 모드 전환·스페이스·커서이동 직전에 호출.
  uint32_t flush();

  // 조합 영역에서 한 자모만 되돌리기(백스페이스).
  // 반환: true=조합 내부에서 처리됨(에디터는 아무것도 지우지 않음),
  //       false=조합이 비어있어 처리 못함(에디터가 일반 백스페이스 수행).
  bool backspace();

  bool     isComposing() const { return cho_ >= 0 || jung_ >= 0 || jong_ > 0; }
  uint32_t composing()   const { return currentCodepoint(); }
  void     reset();

  // UTF-8 인코딩 헬퍼 (코드포인트 → 바이트열, 널종료). 반환: 바이트 수.
  static int encodeUtf8(uint32_t cp, char out[5]);

 private:
  int cho_;   // 초성 인덱스 0..18, 없음=-1
  int jung_;  // 중성 인덱스 0..20, 없음=-1
  int jong_;  // 종성 인덱스 0..27, 없음=0

  uint32_t currentCodepoint() const;  // 현재 (cho_,jung_,jong_) → 코드포인트
  uint32_t startNew(int cho, int jung, int jong);  // 현재 확정 후 새 상태로
};

}  // namespace hangul
