// radio_none — Stick(ESP-NOW) 받기를 끈 빌드(CONFIG_X4_STICK_RX=n, 공개판 기본).
// radio_rx 와 같은 함수를 두되 ESP-NOW 는 켜지 않는다. 키는 BLE 키보드(kbd_ble)로만 온다.
// Wi-Fi 는 켠다: 메모 앱 보내기(wifi_sync) · Wi-Fi 메뉴가 Wi-Fi 가 켜져 있다고 보고 돈다.
// 채널도 radio_rx 와 같이 맞춘다(wifi_sync 가 보내기 뒤 이 채널로 돌아온다).
#include "radio_rx.h"

#include "esp_wifi.h"
#include "sdkconfig.h"

namespace radio {

esp_err_t start(PacketSink) {
  esp_err_t err;
  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  if ((err = esp_wifi_init(&cfg)) != ESP_OK) return err;
  esp_wifi_set_storage(WIFI_STORAGE_RAM);
  if ((err = esp_wifi_set_mode(WIFI_MODE_STA)) != ESP_OK) return err;
  if ((err = esp_wifi_start()) != ESP_OK) return err;
  return esp_wifi_set_channel(CONFIG_MEMO_ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE);
}

void setLocal(uint8_t, uint8_t) {}
bool requestCommit() { return false; }  // 조합 중인 글자는 BLE 길(keyTask)이 확정한다
void pause(bool) {}
Info info() { return Info{}; }  // 짝지은 Stick 없음

}  // namespace radio
