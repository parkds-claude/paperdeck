#include "screen.h"

#include <atomic>
#include <cstring>
#include <vector>

#include "canvas.h"
#include "epd.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "wave.h"

namespace screen {

namespace {

const char* TAG = "screen";
const int FULL_AFTER = 30;               // 빠른 갱신 이만큼 뒤에는
// 이만큼 쉴 때 반 갱신. 2026-12-04 사용자: 4초면 생각하다 다시 칠 때 반 갱신(약 1.5초)에 걸려 입력이 멈췄다.
// 잔상은 Ctrl+R(또는 Confirm 단추)로 직접 지우고, 저절로는 1분 쉰 뒤에만 한다.
const uint32_t IDLE_FOR_FULL_MS = 60000;
const uint32_t BATCH_MS = 15;            // 잇단 키를 한 번에 그리려고 잠깐 기다린다

#ifdef CONFIG_MEMO_FLIP
const bool FLIP = true;
#else
const bool FLIP = false;
#endif

uint8_t s_fb[canvas::BYTES];  // 화면 버퍼 48,000바이트(내부 RAM)
canvas::Canvas s_cv(s_fb, FLIP);
view::View* s_view = nullptr;
const font::BitmapFont* s_body = nullptr;

editor::Editor* s_ed = nullptr;
SemaphoreHandle_t s_edMu = nullptr;
StatusFn s_statusFn = nullptr;
TaskHandle_t s_task = nullptr;
SemaphoreHandle_t s_drawMu = nullptr;  // 그림판과 패널
std::atomic<bool> s_needFull(true);  // 읽고 지우기를 한 번에(exchange): 그 사이에 온 요청을 잃지 않게
volatile bool s_paused = false;
bool s_firstFull = true;  // 켠 뒤 첫 그림은 전체 갱신(잠에서 깬 패널의 잔상까지 지운다)
bool s_asleep = false;    // 패널을 재웠다(showOff 뒤)
int s_wave = 0;           // 메모 타이핑 파형(wave.h). 기록용

uint32_t nowMs() { return (uint32_t)(esp_timer_get_time() / 1000); }

// 그림판 전체를 패널로. 첫 번째는 전체 갱신.
// typing: 메모 타이핑의 빠른 갱신(맞춤 파형을 쓸 수 있다). 책 · 메뉴 · 알림은 늘 칩 기본 파형.
void pushAll(bool fast, bool typing = false) {
  epd::Mode m = fast ? epd::Mode::Fast : (s_firstFull ? epd::Mode::Full : epd::Mode::Half);
  s_firstFull = false;
  epd::show(s_fb, m, typing);
}

// 패널 아날로그 전원은 쓰는 동안 켜 둔다(잠들 때 epd::sleep 이 끈다). SUMI 와 같다.
// 2026-12-03: 3초 쉬면 끄게 했더니 맨 위 제목이 빠른 갱신마다 깜빡였다(사용자 보고). SUMI 는 끈 뒤에는
// 앞 그림(RED RAM)을 믿지 않고 반 갱신을 한다. 끄지 않는 쪽으로 되돌렸다.

void task(void*) {
  const int n = s_ed->rows();
  std::vector<uint32_t> drawn((size_t)n, 0);
  uint32_t drawnStatus = 0;
  uint32_t drawnHeader = 0;
  int partials = 0;
  uint32_t lastDraw = nowMs();

  for (;;) {
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(500));
    if (s_paused) continue;
    vTaskDelay(pdMS_TO_TICKS(BATCH_MS));

    const bool full = s_needFull.exchange(false);  // 그리는 동안 온 요청은 다음 차례에 그린다
    std::vector<int> which;
    std::vector<editor::Editor::Row> rowsData;
    xSemaphoreTake(s_edMu, portMAX_DELAY);
    for (int r = 0; r < n; ++r) {
      const uint32_t sig = s_ed->rowSignature(r);
      if (full || sig != drawn[(size_t)r]) {
        which.push_back(r);
        rowsData.push_back(s_ed->row(r));
        drawn[(size_t)r] = sig;
      }
    }
    xSemaphoreGive(s_edMu);
    Status st;
    memset(&st, 0, sizeof(st));
    s_statusFn(&st);
    const uint32_t sh = view::hashStatus(st);
    const bool statusChanged = full || sh != drawnStatus;
    const uint32_t hh = view::hashHeader(st);
    const bool headerChanged = full || hh != drawnHeader;

    if (which.empty() && !statusChanged && !headerChanged) {
      if (partials >= FULL_AFTER && nowMs() - lastDraw >= IDLE_FOR_FULL_MS) {
        s_needFull = true;
        xTaskNotifyGive(s_task);
      }
      continue;
    }

    xSemaphoreTake(s_drawMu, portMAX_DELAY);
    if (s_paused) {  // 알림이 화면을 차지했다. 다시 시작할 때 전체를 그린다
      xSemaphoreGive(s_drawMu);
      continue;
    }
    // 바뀐 논리 줄 범위 [y0, y1)
    int y0 = canvas::H, y1 = 0;
    auto touch = [&](int a, int b) {
      if (a < y0) y0 = a;
      if (b > y1) y1 = b;
    };
    if (full) s_cv.clear();
    for (size_t i = 0; i < which.size(); ++i) {
      s_view->row(which[i], rowsData[i]);
      touch(s_view->rowTop(which[i]), s_view->rowTop(which[i]) + s_view->lineHeight());
    }
    if (headerChanged) {
      s_view->header(st);
      touch(0, view::HEADER_H);
    }
    if (statusChanged) {
      s_view->status(st);
      touch(view::BAR_TOP, canvas::H);
    }
    if (full) {
      pushAll(false);
    } else {
      // 바뀐 줄 범위만이 아니라 화면 전체를 보내고 빠른 갱신한다(SUMI 의 늘 쓰는 길, 보내기 +20ms).
      // 2026-12-03: 줄 범위(epd::showRows)만 보내니 마지막 줄을 칠 때 그 위 줄이 위아래로 흔들렸다(사용자 보고).
      pushAll(true, true);
    }
    xSemaphoreGive(s_drawMu);
    ESP_LOGI(TAG, "그림: 줄 %d개, 제목 %d, 막대 %d, 창 %d~%d, %s %dms, 파형 %d", (int)which.size(),
             headerChanged ? 1 : 0, statusChanged ? 1 : 0, full ? 0 : y0, full ? canvas::H : y1, full ? "반" : "빠른",
             epd::lastRefreshMs(), s_wave);

    drawnStatus = sh;
    drawnHeader = hh;
    partials = full ? 0 : partials + 1;
    lastDraw = nowMs();
  }
}

// 알림 화면: 그리기 작업을 멈추고 그림판을 차지한다. 끝나면 drawMu 를 놓는다.
void takeScreen() {
  s_paused = true;
  if (s_drawMu) xSemaphoreTake(s_drawMu, portMAX_DELAY);
}

void giveScreen() {
  if (s_drawMu) xSemaphoreGive(s_drawMu);
}

}  // namespace

int textWidth() { return view::textWidth(); }

int rows(const font::BitmapFont& f) { return view::rows(f); }

esp_err_t init(const font::BitmapFont* body, const font::BitmapFont* status) {
  s_body = body;
  const font::BitmapFont* small = status && status->loaded() ? status : body;
  if (small != status) ESP_LOGW(TAG, "상태 글꼴을 못 읽어 본문 글꼴로 상태 막대를 그린다");
  s_view = new view::View(s_cv, *body, *small);
  s_drawMu = xSemaphoreCreateMutex();
  s_cv.clear();
  return epd::init();
}

esp_err_t start(editor::Editor* ed, SemaphoreHandle_t edMu, StatusFn fn) {
  s_ed = ed;
  s_edMu = edMu;
  s_statusFn = fn;
  s_needFull = true;
  if (xTaskCreate(task, "screen", 8192, nullptr, 4, &s_task) != pdPASS) return ESP_ERR_NO_MEM;  // PaperDIY 판과 같다
  return ESP_OK;
}

void kick() {
  if (s_task) xTaskNotifyGive(s_task);
}

void requestFull() {
  s_needFull = true;
  kick();
}

void showLines(const char* const* lines, int count, bool fast) {
  takeScreen();
  if (!s_asleep && s_body && s_body->loaded()) {
    s_view->lines(lines, count);
    pushAll(fast);
  } else {
    ESP_LOGW(TAG, "알림을 그리지 못한다(글꼴 없음 또는 패널 잠). 첫 줄: %s", count > 0 && lines[0] ? lines[0] : "");
  }
  giveScreen();
}

void showMessage(const char* line1, const char* line2) {
  const char* lines[2] = {line1, line2};
  showLines(lines, 2);
}

void showOff(const char* caption, const uint8_t* art, size_t artLen) {
  takeScreen();
  if (!s_asleep) {
    s_view->off(caption, art, artLen);
    pushAll(false);
    epd::sleep();
    s_asleep = true;
  }
  giveScreen();
}

void showPage(const Status& st, const std::vector<editor::Editor::Row>& rows, bool fast) {
  takeScreen();
  if (!s_asleep) {
    s_view->page(st, rows);
    pushAll(fast);
    ESP_LOGI(TAG, "책 쪽: 줄 %d개, %s %dms", (int)rows.size(), fast ? "빠른" : "반", epd::lastRefreshMs());
  }
  giveScreen();
}

void resume() {
  s_paused = false;
  requestFull();
}

void setWave(int variant) {
  uint8_t lut[wave::LUT_BYTES];
  const bool custom = wave::build(variant, lut);
  if (s_drawMu) xSemaphoreTake(s_drawMu, portMAX_DELAY);  // 그리는 중에 표를 바꾸지 않게
  epd::setFastWave(custom ? lut : nullptr);
  s_wave = custom ? variant : 0;
  if (s_drawMu) xSemaphoreGive(s_drawMu);
  ESP_LOGI(TAG, "타이핑 파형 %d(%d프레임)", s_wave, wave::frames(s_wave));
  requestFull();
}

}  // namespace screen
