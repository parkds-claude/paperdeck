#include "board.h"

#include "driver/gpio.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

namespace board {

namespace {

const char* TAG = "board";

const adc_channel_t CH_BATTERY = ADC_CHANNEL_0;  // GPIO0
const adc_channel_t CH_LADDER1 = ADC_CHANNEL_1;  // GPIO1
const adc_channel_t CH_LADDER2 = ADC_CHANNEL_2;  // GPIO2
const gpio_num_t PIN_POWER = GPIO_NUM_3;
const gpio_num_t PIN_USB = GPIO_NUM_20;

const int POLL_MS = 10;

adc_oneshot_unit_handle_t s_adc = nullptr;
adc_cali_handle_t s_cali = nullptr;
SemaphoreHandle_t s_adcMu = nullptr;  // 단추 작업과 전지 읽기가 함께 쓴다
QueueHandle_t s_events = nullptr;

int readRaw(adc_channel_t ch) {
  int v = -1;
  xSemaphoreTake(s_adcMu, portMAX_DELAY);
  if (adc_oneshot_read(s_adc, ch, &v) != ESP_OK) v = -1;
  xSemaphoreGive(s_adcMu);
  return v;
}

// 지금 눌린 단추 하나(여럿이면 앞 순서). 전원 단추가 먼저다.
Button readButton(int* a1, int* a2) {
  *a1 = readRaw(CH_LADDER1);
  *a2 = readRaw(CH_LADDER2);
  if (gpio_get_level(PIN_POWER) == 0) return Button::Power;
  Button b = buttonFromAdc1(*a1);
  if (b != Button::None) return b;
  return buttonFromAdc2(*a2);
}

void task(void*) {
  Debouncer d;  // 켤 때 눌려 있던 단추(깨운 전원 단추)는 뗄 때까지 무시한다
  for (;;) {
    int a1, a2;
    const Button now = readButton(&a1, &a2);
    Edge out[3];
    const int n = d.feed(now, (uint32_t)(esp_timer_get_time() / 1000), out);
    for (int i = 0; i < n; ++i) {
      Event e = {out[i].button, out[i].kind, out[i].heldMs, a1, a2};
      xQueueSend(s_events, &e, 0);  // 넘치면 버린다(사람 손이 그렇게 빠르지 않다)
    }
    vTaskDelay(pdMS_TO_TICKS(POLL_MS));
  }
}

}  // namespace

esp_err_t init() {
  s_adcMu = xSemaphoreCreateMutex();
  s_events = xQueueCreate(16, sizeof(Event));

  adc_oneshot_unit_init_cfg_t unit = {};
  unit.unit_id = ADC_UNIT_1;
  ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit, &s_adc));
  adc_oneshot_chan_cfg_t ch = {};
  ch.atten = ADC_ATTEN_DB_12;
  ch.bitwidth = ADC_BITWIDTH_12;
  ESP_ERROR_CHECK(adc_oneshot_config_channel(s_adc, CH_BATTERY, &ch));
  ESP_ERROR_CHECK(adc_oneshot_config_channel(s_adc, CH_LADDER1, &ch));
  ESP_ERROR_CHECK(adc_oneshot_config_channel(s_adc, CH_LADDER2, &ch));
  adc_cali_curve_fitting_config_t cal = {};
  cal.unit_id = ADC_UNIT_1;
  cal.chan = CH_BATTERY;
  cal.atten = ADC_ATTEN_DB_12;
  cal.bitwidth = ADC_BITWIDTH_12;
  if (adc_cali_create_scheme_curve_fitting(&cal, &s_cali) != ESP_OK) {
    ESP_LOGW(TAG, "ADC 보정 없음. 전지 값이 덜 정확하다");
    s_cali = nullptr;
  }

  // 깊은 잠에서 잡아 둔 핀을 풀어 새로 읽는다(SUMI 와 같다).
  gpio_deep_sleep_hold_dis();
  gpio_config_t pw = {};
  pw.pin_bit_mask = 1ULL << PIN_POWER;
  pw.mode = GPIO_MODE_INPUT;
  pw.pull_up_en = GPIO_PULLUP_ENABLE;
  ESP_ERROR_CHECK(gpio_config(&pw));
  gpio_config_t usb = {};
  usb.pin_bit_mask = 1ULL << PIN_USB;
  usb.mode = GPIO_MODE_INPUT;
  usb.pull_down_en = GPIO_PULLDOWN_ENABLE;  // 떠 있으면 낮게. 꽂히면 맥 쪽이 이긴다
  ESP_ERROR_CHECK(gpio_config(&usb));

  if (xTaskCreate(task, "buttons", 3072, nullptr, 5, nullptr) != pdPASS) return ESP_ERR_NO_MEM;
  return ESP_OK;
}

bool nextEvent(Event* e, TickType_t wait) { return xQueueReceive(s_events, e, wait) == pdTRUE; }

const char* name(Button b) {
  switch (b) {
    case Button::Back: return "Back";
    case Button::Confirm: return "Confirm";
    case Button::Left: return "Left";
    case Button::Right: return "Right";
    case Button::Up: return "Up";
    case Button::Down: return "Down";
    case Button::Power: return "Power";
    default: return "None";
  }
}

int batteryMv() {
  int sum = 0, n = 0;
  for (int i = 0; i < 8; ++i) {  // 여덟 번 읽어 평균(흔들림 줄이기)
    int raw = readRaw(CH_BATTERY);
    if (raw < 0) continue;
    int mv = raw;
    if (s_cali) {
      if (adc_cali_raw_to_voltage(s_cali, raw, &mv) != ESP_OK) continue;
    } else {
      mv = raw * 3300 / 4095;
    }
    sum += mv;
    ++n;
  }
  return n ? (sum / n) * 2 : 0;
}

int batteryPercent() {
  int mv = batteryMv();
  return mv > 0 ? percentFromMv(mv) : -1;
}

bool usbConnected() { return gpio_get_level(PIN_USB) == 1; }

void deepSleep() {
  while (gpio_get_level(PIN_POWER) == 0) vTaskDelay(pdMS_TO_TICKS(20));  // 누른 채 자면 곧바로 깬다
  vTaskDelay(pdMS_TO_TICKS(50));
  esp_deep_sleep_enable_gpio_wakeup(1ULL << PIN_POWER, ESP_GPIO_WAKEUP_GPIO_LOW);
  // 모든 핀을 지금 상태로 잡아 둔다. X4 의 전원(LDO)이 켜진 채 남고, 떠 있는 핀이 전류를 먹지 않는다(SUMI).
  gpio_deep_sleep_hold_en();
  esp_deep_sleep_start();
}

}  // namespace board
