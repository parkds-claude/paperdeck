#pragma once
//
// epd — X4 의 4.26인치 전자종이(SSD1677, 800×480 흑백)를 SPI 로 부린다.
// 명령 순서는 이 X4 에서 돌던 SUMI 의 EInkDisplay(X4 쪽)를 따랐다.
//   - BW RAM(0x24)에 새 그림, RED RAM(0x26)에 앞 그림을 둔다. 빠른 갱신은 둘을 견주어 바뀐 점만 움직인다.
//   - 갱신이 끝나면 RED RAM 에 지금 그림을 다시 써서 다음 빠른 갱신의 앞 그림으로 쓴다.
// 화면 버퍼는 패널 RAM 과 같은 꼴(한 줄 100바이트, 비트 1 = 흰색, 왼쪽 비트가 MSB)이다.
//
#include <cstdint>
#include "esp_err.h"

namespace epd {

const int WIDTH = 800;
const int HEIGHT = 480;
const int STRIDE = WIDTH / 8;
const int BYTES = STRIDE * HEIGHT;

enum class Mode {
  Full,  // 깜빡이며 다 지운다(잔상 없음, 약 3~4초)
  Half,  // 덜 깜빡이는 전체 갱신(SUMI 기록 1.7초)
  Fast,  // 바뀐 점만(깜빡임 없음)
};

// SPI 버스와 화면 칩을 켠다. 칩의 두 RAM 을 흰색으로 채운다(화면은 아직 바뀌지 않는다).
esp_err_t init();

// 화면 버퍼 전체를 보낸다. customWave 이고 맞춤 파형이 있으면 빠른 갱신에 그 파형을 쓴다.
void show(const uint8_t* buf, Mode mode, bool customWave = false);

// 빠른 갱신용 맞춤 파형(wave::build 의 110바이트 표)을 둔다. nullptr 이면 칩 기본 파형.
// 반 · 전체 갱신은 늘 칩 기본 파형을 다시 싣는다.
void setFastWave(const uint8_t* lut);

// 패널 줄 y..y+h 만 보내고 빠른 갱신한다(폭은 늘 800).
void showRows(const uint8_t* buf, int y, int h);

// 아날로그 전원을 끈다(그림은 남는다). 다음 갱신 때 스스로 다시 켠다.
void powerOff();

// 화면 칩을 깊은 잠에 넣는다. 다시 쓰려면 init() 부터.
void sleep();

// 마지막 갱신에 걸린 시간(ms)
int lastRefreshMs();

}  // namespace epd
