#pragma once
//
// wave — 빠른 갱신에 쓸 맞춤 파형 표(SSD1677 명령 0x32). 화면 칩 없이 맥에서 시험한다.
//
// 2026-12-04: 칩 기본 빠른 갱신은 418ms 다. 타이핑이 시원하게 보이도록 짧은 파형을 쓴다(잔상은 괜찮다).
// 실측(X4): 1 · 3 = 8프레임 40ms, 2 · 4 = 4프레임 20ms. 1 · 2 의 극으로 글자가 바르게 나왔다.
// 꼴(SUMI 의 X4 회색 파형과 같다): 110바이트
//   [0..49]   전압 고르기(VS) L0..L4, 줄마다 10묶음. 한 바이트 = 묶음의 A·B·C·D 단계 2비트씩
//             (00 = VSS, 01 = VSH1, 10 = VSL, 11 = VSH2)
//   [50..99]  시간(TP · RP) 10묶음 × 5바이트: A·B·C·D 단계 프레임 수, 되풀이 수
//   [100..104] 프레임 빠르기
//   [105..109] VGH(0x03) · VSH1 · VSH2 · VSL(0x04) · VCOM(0x2C)
// 빠른 갱신은 RED(앞 그림)와 BW(새 그림)를 견준다. L0 · L3 은 바뀌지 않는 점, L1 · L2 는 바뀌는 점이다.
// L1 · L2 중 어느 쪽이 흰색→검정인지, 어느 전압이 검정으로 미는지 확인 못 함. 그래서 극을 바꾼 짝을 둔다.
//
#include <cstdint>

namespace wave {

const int COUNT = 5;        // 0 = 칩 기본(OTP), 1..4 = 실험 파형
// 처음 켤 때(NVS 에 고른 값이 없을 때) 쓰는 파형. 2026-12-04 사용자가 1~4 를 쳐 보고 2 를 골랐다
// (실측 한 번 그리기 20ms, 칩 기본 418ms. 잔상은 남아도 된다: 초안 쓰기가 목적).
const int DEFAULT_VARIANT = 2;
const int LUT_BYTES = 110;

// variant 의 파형 표를 out 에 채운다. 0(칩 기본)이거나 범위 밖이면 false(out 은 그대로).
bool build(int variant, uint8_t out[LUT_BYTES]);

// variant 가 바뀌는 점을 미는 프레임 수. 0(칩 기본) · 범위 밖은 0.
int frames(int variant);

}  // namespace wave
