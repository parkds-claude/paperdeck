#pragma once
//
// kbd_ble — X4 가 BLE 키보드(로지텍 Craft 같은 것)를 Stick 없이 바로 받는다(NimBLE 중앙, 2026-12-04).
//   - 짝짓기: startPairing() 으로 찾기 → 가장 센 키보드에 붙기 → 숫자 6자리를 X4 에 보이고 키보드로 친다.
//   - 짝 기억은 NVS 에 둔다(CONFIG_BT_NIMBLE_NVS_PERSIST). 키보드를 깨우면 저절로 다시 붙는다.
//   - 키 보고서는 Item 으로 줄(queue)에 넣는다. 한글 조합 · 되풀이는 main 의 keyin 작업이 한다.
//   - Classic 키보드(JTK-188)는 못 받는다(ESP32-C3 은 BLE 만 된다). 그때는 Stick → ESP-NOW 길을 쓴다.
//   - 모든 NimBLE 일은 NimBLE 호스트 작업 하나에서 한다. 다른 작업은 아래 함수로 청하기만 한다.
//
#include <cstdint>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

namespace kbd {

enum class State : uint8_t {
  Off,         // 블루투스를 켜지 못했다(메모리 등)
  Idle,        // 짝 기억이 없다
  Waiting,     // 짝 기억이 있다. 키보드가 깨기를 기다린다
  Searching,   // 짝짓기: 키보드를 찾는 중
  Connecting,  // 짝짓기: 고른 키보드에 붙는 중
  Passkey,     // 짝짓기: 숫자를 키보드로 칠 차례
  Securing,    // 붙었다. 암호화 · 짝 맺는 중
  Discovering, // 암호화됐다. 키보드 보고서를 찾는 중
  Ready,       // 키를 받는다
};

struct Info {
  State state;
  bool pairing;      // 짝짓기 중(startPairing 뒤, 끝나거나 그만둘 때까지)
  bool paired;       // 이번 짝짓기가 끝났다(새 키보드를 기억했다)
  uint32_t passkey;  // State::Passkey 일 때 보일 숫자
  char name[32];     // 짝짓는 키보드 이름(모르면 빈 글)
  int fails;         // 이번 짝짓기에서 실패한 수(숫자 틀림 등)
};

enum class ItemKind : uint8_t { Report, Disconnected, Commit };

// 줄에 넣는 일. Commit 은 main 이 넣는다(조합 확정 청하기).
struct Item {
  ItemKind kind;
  uint8_t mod;
  uint8_t keys[6];
};

// 블루투스를 켜고 호스트 작업을 띄운다. 키 보고서 · 끊김은 q 에 넣는다(가득 차면 버린다).
// Wi-Fi(radio::start) 뒤에 부른다. 실패하면 Off 로 남고 Stick 길은 그대로 쓴다.
esp_err_t start(QueueHandle_t q);

void startPairing();  // 짝짓기를 시작한다(붙어 있는 키보드는 끊는다)
void stopPairing();   // 짝짓기를 그만둔다(기억한 키보드가 있으면 다시 기다린다)
Info info();

}  // namespace kbd
