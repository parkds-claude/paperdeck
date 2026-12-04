#include "epd.h"

#include <cstring>
#include <initializer_list>

#include "wave.h"

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace epd {

namespace {

const char* TAG = "epd";

// 핀(SUMI src/main.cpp, Adafruit · CircuitPython board.c 와 같다)
const gpio_num_t PIN_SCK = GPIO_NUM_8;
const gpio_num_t PIN_MOSI = GPIO_NUM_10;
const gpio_num_t PIN_MISO = GPIO_NUM_7;  // microSD 가 쓴다. 화면은 읽지 않는다
const gpio_num_t PIN_CS = GPIO_NUM_21;
const gpio_num_t PIN_DC = GPIO_NUM_4;
const gpio_num_t PIN_RST = GPIO_NUM_5;
const gpio_num_t PIN_BUSY = GPIO_NUM_6;  // 높음 = 바쁨

const int SPI_HZ = 40 * 1000 * 1000;
const int CHUNK = 4000;  // 한 번에 보내는 바이트(DMA 한 덩이)

// SSD1677 명령
const uint8_t CMD_DRIVER_OUTPUT = 0x01;
const uint8_t CMD_BOOSTER = 0x0C;
const uint8_t CMD_DEEP_SLEEP = 0x10;
const uint8_t CMD_DATA_ENTRY = 0x11;
const uint8_t CMD_SOFT_RESET = 0x12;
const uint8_t CMD_TEMP_SENSOR = 0x18;
const uint8_t CMD_WRITE_TEMP = 0x1A;
const uint8_t CMD_MASTER_ACTIVATION = 0x20;
const uint8_t CMD_UPDATE_CTRL1 = 0x21;
const uint8_t CMD_UPDATE_CTRL2 = 0x22;
const uint8_t CMD_WRITE_BW = 0x24;
const uint8_t CMD_WRITE_RED = 0x26;
const uint8_t CMD_BORDER = 0x3C;
const uint8_t CMD_RAM_X_RANGE = 0x44;
const uint8_t CMD_RAM_Y_RANGE = 0x45;
const uint8_t CMD_AUTO_WRITE_BW = 0x46;
const uint8_t CMD_AUTO_WRITE_RED = 0x47;
const uint8_t CMD_RAM_X_COUNTER = 0x4E;
const uint8_t CMD_RAM_Y_COUNTER = 0x4F;
const uint8_t CMD_GATE_VOLTAGE = 0x03;
const uint8_t CMD_SOURCE_VOLTAGE = 0x04;
const uint8_t CMD_WRITE_VCOM = 0x2C;
const uint8_t CMD_WRITE_LUT = 0x32;
const int LUT_SEND = 105;  // 0x32 로 보내는 바이트(그 뒤 5바이트는 전압 명령)

const uint8_t CTRL1_NORMAL = 0x00;      // RED 와 BW 를 견준다(빠른 갱신)
const uint8_t CTRL1_BYPASS_RED = 0x40;  // RED 를 0 으로 본다(전체 · 반 갱신)

spi_device_handle_t s_dev = nullptr;
bool s_on = false;  // 아날로그 전원 · 시계가 켜져 있는가
int s_lastMs = 0;
alignas(4) uint8_t s_wave[wave::LUT_BYTES];  // 맞춤 파형(DMA 로 보내게 내부 RAM)
bool s_waveSet = false;

// DC 핀은 거래 직전에 맞춘다(user 칸에 0 = 명령, 1 = 자료).
void IRAM_ATTR preCb(spi_transaction_t* t) { gpio_set_level(PIN_DC, (int)(intptr_t)t->user); }

void send(bool data, const uint8_t* p, size_t n) {
  while (n > 0) {
    size_t len = n > (size_t)CHUNK ? (size_t)CHUNK : n;
    spi_transaction_t t;
    memset(&t, 0, sizeof(t));
    t.length = len * 8;
    t.tx_buffer = p;
    t.user = (void*)(intptr_t)(data ? 1 : 0);
    ESP_ERROR_CHECK(spi_device_polling_transmit(s_dev, &t));
    p += len;
    n -= len;
  }
}

void cmd(uint8_t c) { send(false, &c, 1); }

void data(uint8_t d) {
  // 화면 버퍼가 아닌 짧은 자료는 거래 구조체 안에 담아 보낸다(DMA 가 읽을 수 있는 곳).
  spi_transaction_t t;
  memset(&t, 0, sizeof(t));
  t.flags = SPI_TRANS_USE_TXDATA;
  t.length = 8;
  t.tx_data[0] = d;
  t.user = (void*)1;
  ESP_ERROR_CHECK(spi_device_polling_transmit(s_dev, &t));
}

void cmdData(uint8_t c, std::initializer_list<uint8_t> d) {
  cmd(c);
  for (uint8_t b : d) data(b);
}

void waitBusy(const char* what) {
  int64_t start = esp_timer_get_time();
  while (gpio_get_level(PIN_BUSY) == 1) {
    vTaskDelay(1);
    if (esp_timer_get_time() - start > 10 * 1000 * 1000) {
      ESP_LOGW(TAG, "%s: 10초 넘게 바쁨, 넘어간다", what);
      return;
    }
  }
}

void reset() {
  gpio_set_level(PIN_RST, 1);
  vTaskDelay(pdMS_TO_TICKS(20));
  gpio_set_level(PIN_RST, 0);
  vTaskDelay(pdMS_TO_TICKS(2));
  gpio_set_level(PIN_RST, 1);
  vTaskDelay(pdMS_TO_TICKS(20));
}

// RAM 창. 패널은 Y 를 거꾸로 센다(데이터 입력 0x01 = X 늘림, Y 줄임). 버퍼 줄 0 이 맨 위다.
void setRamArea(int x, int y, int w, int h) {
  y = HEIGHT - y - h;
  cmdData(CMD_DATA_ENTRY, {0x01});
  cmdData(CMD_RAM_X_RANGE, {(uint8_t)(x % 256), (uint8_t)(x / 256), (uint8_t)((x + w - 1) % 256),
                            (uint8_t)((x + w - 1) / 256)});
  cmdData(CMD_RAM_Y_RANGE, {(uint8_t)((y + h - 1) % 256), (uint8_t)((y + h - 1) / 256), (uint8_t)(y % 256),
                            (uint8_t)(y / 256)});
  cmdData(CMD_RAM_X_COUNTER, {(uint8_t)(x % 256), (uint8_t)(x / 256)});
  cmdData(CMD_RAM_Y_COUNTER, {(uint8_t)((y + h - 1) % 256), (uint8_t)((y + h - 1) / 256)});
}

void writeRam(uint8_t which, const uint8_t* p, size_t n) {
  cmd(which);
  send(true, p, n);
}

// 맞춤 파형을 칩에 싣는다(SUMI setCustomLUT 와 같은 순서). 다음 갱신은 LUT 읽기 비트 없이(0x0C) 한다.
void loadWave() {
  cmd(CMD_WRITE_LUT);
  send(true, s_wave, LUT_SEND);
  cmdData(CMD_GATE_VOLTAGE, {s_wave[105]});
  cmdData(CMD_SOURCE_VOLTAGE, {s_wave[106], s_wave[107], s_wave[108]});
  cmdData(CMD_WRITE_VCOM, {s_wave[109]});
}

void refresh(Mode mode, bool turnOff, bool customWave = false) {
  int64_t start = esp_timer_get_time();
  const bool custom = mode == Mode::Fast && customWave && s_waveSet;
  if (custom) loadWave();
  cmdData(CMD_UPDATE_CTRL1, {mode == Mode::Fast ? CTRL1_NORMAL : CTRL1_BYPASS_RED});
  uint8_t m = 0;
  if (!s_on) {
    m |= 0xC0;  // 시계 · 아날로그 켜기
    s_on = true;
  }
  if (turnOff) {
    m |= 0x03;  // 끝나면 아날로그 · 시계 끄기
    s_on = false;
  }
  if (mode == Mode::Full) {
    m |= 0x34;
  } else if (mode == Mode::Half) {
    cmdData(CMD_WRITE_TEMP, {0x5A});  // 높은 온도로 적어 빠른 파형을 고른다(SUMI)
    m |= 0xD4;
  } else {
    m |= custom ? 0x0C : 0x1C;  // 맞춤 파형이면 칩 기본 파형을 다시 읽지 않는다
  }
  cmdData(CMD_UPDATE_CTRL2, {m});
  cmd(CMD_MASTER_ACTIVATION);
  waitBusy(mode == Mode::Full ? "전체 갱신" : mode == Mode::Half ? "반 갱신" : "빠른 갱신");
  s_lastMs = (int)((esp_timer_get_time() - start) / 1000);
}

}  // namespace

esp_err_t init() {
  gpio_config_t out = {};
  out.pin_bit_mask = (1ULL << PIN_DC) | (1ULL << PIN_RST);
  out.mode = GPIO_MODE_OUTPUT;
  ESP_ERROR_CHECK(gpio_config(&out));
  gpio_config_t in = {};
  in.pin_bit_mask = 1ULL << PIN_BUSY;
  in.mode = GPIO_MODE_INPUT;
  ESP_ERROR_CHECK(gpio_config(&in));

  if (!s_dev) {
    spi_bus_config_t bus = {};
    bus.mosi_io_num = PIN_MOSI;
    bus.miso_io_num = PIN_MISO;
    bus.sclk_io_num = PIN_SCK;
    bus.quadwp_io_num = -1;
    bus.quadhd_io_num = -1;
    bus.max_transfer_sz = CHUNK;
    esp_err_t err = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;
    spi_device_interface_config_t dev = {};
    dev.clock_speed_hz = SPI_HZ;
    dev.mode = 0;
    dev.spics_io_num = PIN_CS;
    dev.queue_size = 1;
    dev.pre_cb = preCb;
    err = spi_bus_add_device(SPI2_HOST, &dev, &s_dev);
    if (err != ESP_OK) return err;
  }

  reset();
  cmd(CMD_SOFT_RESET);
  waitBusy("소프트 리셋");
  cmdData(CMD_TEMP_SENSOR, {0x80});  // 칩 안 온도 센서
  cmdData(CMD_BOOSTER, {0xAE, 0xC7, 0xC3, 0xC0, 0x40});
  cmdData(CMD_DRIVER_OUTPUT, {(uint8_t)((HEIGHT - 1) % 256), (uint8_t)((HEIGHT - 1) / 256), 0x02});
  cmdData(CMD_BORDER, {0x01});
  setRamArea(0, 0, WIDTH, HEIGHT);
  cmdData(CMD_AUTO_WRITE_BW, {0xF7});
  waitBusy("BW 지우기");
  cmdData(CMD_AUTO_WRITE_RED, {0xF7});
  waitBusy("RED 지우기");
  s_on = false;
  ESP_LOGI(TAG, "화면 칩 준비");
  return ESP_OK;
}

void show(const uint8_t* buf, Mode mode, bool customWave) {
  setRamArea(0, 0, WIDTH, HEIGHT);
  writeRam(CMD_WRITE_BW, buf, BYTES);
  if (mode != Mode::Fast) writeRam(CMD_WRITE_RED, buf, BYTES);
  refresh(mode, false, customWave);
  if (mode == Mode::Fast) {
    setRamArea(0, 0, WIDTH, HEIGHT);
    writeRam(CMD_WRITE_RED, buf, BYTES);  // 다음 빠른 갱신의 앞 그림
  }
}

void showRows(const uint8_t* buf, int y, int h) {
  if (y < 0) {
    h += y;
    y = 0;
  }
  if (y + h > HEIGHT) h = HEIGHT - y;
  if (h <= 0) return;
  const uint8_t* rows = buf + (size_t)y * STRIDE;
  setRamArea(0, y, WIDTH, h);
  writeRam(CMD_WRITE_BW, rows, (size_t)h * STRIDE);
  refresh(Mode::Fast, false);
  setRamArea(0, y, WIDTH, h);
  writeRam(CMD_WRITE_RED, rows, (size_t)h * STRIDE);
}

void powerOff() {
  if (!s_on) return;
  cmdData(CMD_UPDATE_CTRL1, {CTRL1_BYPASS_RED});
  cmdData(CMD_UPDATE_CTRL2, {0x03});
  cmd(CMD_MASTER_ACTIVATION);
  waitBusy("화면 전원 끄기");
  s_on = false;
}

void sleep() {
  powerOff();
  cmdData(CMD_DEEP_SLEEP, {0x01});
}

int lastRefreshMs() { return s_lastMs; }

void setFastWave(const uint8_t* lut) {
  if (lut) memcpy(s_wave, lut, sizeof(s_wave));
  s_waveSet = lut != nullptr;
}

}  // namespace epd
