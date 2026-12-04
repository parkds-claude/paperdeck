#include "wave.h"

#include <cstring>

namespace wave {

namespace {

const uint8_t VS_VSH1 = 0x40;  // A 단계 = 01
const uint8_t VS_VSL = 0x80;   // A 단계 = 10
const uint8_t FRAME_RATE = 0x8F;
// SUMI 회색 파형의 전압(이 X4 패널에서 돈 값): VGH, VSH1, VSH2, VSL, VCOM
const uint8_t VOLTS[5] = {0x17, 0x41, 0xA8, 0x32, 0x30};

struct Variant {
  bool swap;      // false: L1 = VSL, L2 = VSH1. true: 반대
  uint8_t frames;
};
// 1 · 2 와 3 · 4 는 극만 다르다. 극이 틀리면 바뀌는 점이 그대로 남는다(글자가 안 나온다).
const Variant VARIANTS[COUNT] = {{false, 0}, {false, 8}, {false, 4}, {true, 8}, {true, 4}};

}  // namespace

int frames(int variant) {
  if (variant <= 0 || variant >= COUNT) return 0;
  return VARIANTS[variant].frames;
}

bool build(int variant, uint8_t out[LUT_BYTES]) {
  if (variant <= 0 || variant >= COUNT) return false;
  const Variant& v = VARIANTS[variant];
  memset(out, 0, LUT_BYTES);
  out[10] = v.swap ? VS_VSH1 : VS_VSL;  // L1 첫 묶음
  out[20] = v.swap ? VS_VSL : VS_VSH1;  // L2 첫 묶음
  out[50] = v.frames;                   // 첫 묶음 A 단계 프레임 수
  for (int i = 100; i < 105; ++i) out[i] = FRAME_RATE;
  memcpy(out + 105, VOLTS, sizeof(VOLTS));
  return true;
}

}  // namespace wave
