// 종이덱 메모 화면(X4)
//
// Stick 수신기가 보낸 편집(한글 조합까지 끝난 것)을 받아 메모를 고치고, X4 전자종이(800×480)에 그리고,
// 내부 플래시에 .txt 로 저장한다. PaperDIY 판(paperdiy-memo/main/main.cpp)을 옮겼다(2026-12-03).
//
//   받기 작업(radio_rx) ──편집──▶ Editor ──▶ 그리기 작업(screen)
//                                   └──▶ 저장(이 파일의 큰 고리, 2초 쉬면 자동)
//   BLE 키보드(kbd_ble) ──키 보고서──▶ 키 작업(keyin: 한글 조합 · 되풀이) ──편집──▶ 같은 길(2026-12-04)
//     Stick 없이 X4 가 BLE 키보드를 바로 받는다. Classic 키보드(JTK-188)는 지금처럼 Stick 을 거친다.
//
// 키보드 단축키(PaperDIY 판과 같다): Ctrl+S 저장, Ctrl+N 새 메모, Ctrl+PageUp/PageDown 앞 · 다음 메모,
//   Ctrl+W Wi-Fi 화면(메모 앱으로 보내기), Ctrl+1 오늘 날짜 넣기.
//   Ctrl+A 글 전체 고르기(이어서 Backspace · Delete 면 모두 지움, 다른 키는 풀기만).
//   Ctrl+9 타이핑 파형 바꾸기(0 칩 기본 → 1 → 2 → 3 → 4. 기본값 2 가 아니면 상태 막대에 "파형 N").
//   Ctrl+R 화면 새로 그리기(잔상 지우기, 약 1.5초). 타이핑 중에는 저절로 하지 않는다(1분 쉬면 한다).
// 메모 앱 보내기: 안 보낸 메모가 있고 1분 동안 키가 없으면 아는 Wi-Fi 로 저절로 보낸다(wifi_sync).
// X4 단추: Left · Right = 앞 · 다음 메모, Up · Down = 한 화면 위 · 아래, Confirm = 저장하고 화면 새로 그리기,
//          Back = 책 읽기 화면(reader, 다시 Back 이면 메모로), 전원 = 저장하고 잠.
//          Confirm 2초 = BLE 키보드 짝짓기(화면의 숫자를 키보드로 치고 Enter, Back 이면 그만).
// 잠: 5분 동안 키도 단추도 없으면 저장하고 잔다(USB 가 꽂혀 있으면 자지 않는다). 전원 단추로 깨면 새로 켜진다.
//
// PaperDIY 판과 다른 점: 전송 모드(microSD 를 USB 드라이브로)가 없다(X4 는 USB 장치가 못 된다).
// 끄기는 전원 칩이 아니라 깊은 잠이다. 메모 한 편은 6천 자까지다(PSRAM 이 없다).
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "board.h"
#include "clock_text.h"
#include "editor/Editor.h"
#include "editor/Utf8.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "font/BitmapFont.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "input/InputMethod.h"
#include "hotkey.h"
#include "input/KeyMap.h"
#include "kbd_ble.h"
#include "keyin.h"
#include "link/MemoLink.h"
#include "memo_name.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "radio_rx.h"
#include "reader.h"
#include "screen.h"
#include "status_text.h"
#include "storage.h"
#include "sync_plan.h"
#include "wave.h"
#include "wifi_menu.h"
#include "wifi_sync.h"

extern const uint8_t font_start[] asm("_binary_hmf26_bin_start");
extern const uint8_t font_end[] asm("_binary_hmf26_bin_end");
extern const uint8_t status_font_start[] asm("_binary_hmf19_bin_start");  // 상태 막대 · 맨 위 줄 19px
extern const uint8_t status_font_end[] asm("_binary_hmf19_bin_end");
extern const uint8_t off_art_start[] asm("_binary_off_bin_start");  // 잠 화면 그림(800×480 1비트, tools/make_off_screen.py)
extern const uint8_t off_art_end[] asm("_binary_off_bin_end");

namespace {

const char* TAG = "main";
// 메모 한 편의 글자 한도. 글 버퍼가 글자마다 4바이트라 6천 자 = 24KB.
// 2026-12-03 X4 에서 잼: 받기를 시작한 뒤 남는 힙 약 116KB, 짧은 메모 하나를 메모 앱에 보낼 때
// 가장 적었을 때 86KB(보내기에 약 30KB). 보낼 때는 파일 글과 보낼 본문(JSON)이 함께 있다.
// 한글 6천 자 = 글 버퍼 24KB + 파일 18KB + 본문 18KB → 남는 힙 약 25KB. 8천 자는 약 6KB 라 줄였다.
const size_t MAX_CHARS = 6000;
const size_t TITLE_CHARS = 200;  // 맨 위 줄에 넘길 제목 글자 수(그 줄에는 이보다 적게 들어간다)
// 파일을 읽을 때의 바이트 한도. 한 글자는 4바이트를 넘지 않으므로 8천 자 파일은 다 들어온다.
// 이보다 큰 파일(다른 데서 넣은 것)은 앞만 읽고 읽기만 한다(통째로 읽다가 메모리가 모자라 다시 켜지기를 되풀이하지 않게).
const size_t MAX_FILE_BYTES = MAX_CHARS * 4;
const uint32_t AUTOSAVE_IDLE_MS = 2000;   // 이만큼 쉬면 저장
const uint32_t AUTOSAVE_MAX_MS = 10000;   // 쉬지 않고 쳐도 첫 고침 뒤 이만큼이면 저장
const uint32_t BATTERY_EVERY_MS = 30000;
const uint32_t CHANNEL_CHECK_MS = 5000;
const uint32_t AUTO_GAP_MS = 3000;          // 20초씩 나눠 보낼 때 사이에 쉬는 시간
const uint32_t AUTO_OFF_MS = 5 * 60 * 1000;  // 이만큼 키 · 단추가 없으면 저장하고 잔다(USB 가 꽂혀 있으면 자지 않는다)
const uint32_t CLOCK_IDLE_MS = 15 * 1000;   // 켠 뒤 이만큼 키가 없으면 시계를 한 번 맞춘다
const uint32_t CLOCK_RETRY_MS = 60 * 1000;  // Ctrl+1 로 시계 맞추기를 다시 해 보는 가장 짧은 사이
const uint32_t COMMIT_WAIT_MS = 1000;       // 조합 확정 글자를 기다리는 시간
const uint32_t COMMIT_RETRY_MS = 250;       // 답이 없으면 이만큼마다 다시 청한다
const uint32_t LOOP_MS = 50;                // 큰 고리가 단추를 기다리는 시간
const uint32_t PAIR_SCREEN_MS = 120 * 1000;  // 짝짓기 화면을 이만큼 두면 그만둔다
const uint32_t PAIR_DONE_MS = 2000;          // 짝짓기가 끝났다는 알림을 보이는 시간
const int KEY_QUEUE_LEN = 200;  // 바로 붙은 키보드의 키 보고서 줄(8바이트씩). 저장 · 보내기로 멈춘 동안 키 약 100개를 든다
const uint32_t FORMAT_HOLD_MS = 5000;       // 저장 칸을 새로 만들려면 Confirm 을 이만큼 누른다

class FontMetrics : public editor::Metrics {
 public:
  explicit FontMetrics(const font::BitmapFont& f) : f_(f) {}
  int advance(uint32_t cp) const override { return f_.advance(cp); }

 private:
  const font::BitmapFont& f_;
};

font::BitmapFont g_font;
font::BitmapFont g_statusFont;  // 상태 막대. 못 읽으면 screen 이 본문 글꼴로 그린다
FontMetrics g_metrics(g_font);
editor::Editor* g_ed = nullptr;
SemaphoreHandle_t g_mu = nullptr;  // g_ed · g_editCount
SemaphoreHandle_t g_pktMu = nullptr;  // onPacket 을 한 번에 하나씩(받기 작업과 키 작업이 함께 부른다)
SemaphoreHandle_t g_keyMu = nullptr;  // 키 작업이 키 하나를 처리하는 동안 쥔다. 큰 고리가 쥐면 키 작업이 멈춘다
QueueHandle_t g_keyQ = nullptr;       // kbd_ble → 키 작업(kbd::Item)
volatile bool g_keyKo = false;        // 바로 붙은 키보드의 한/영 · Caps(상태 막대)
volatile bool g_keyCaps = false;
uint32_t g_editCount = 0;
volatile uint32_t g_lastEditMs = 0;
volatile int g_fileNo = 1;
volatile int g_ownBattery = -1;
volatile bool g_saveFailed = false;
volatile bool g_readOnly = false;    // 한도보다 큰 파일 · 읽지 못한 파일: 저장하지 않는다
volatile bool g_loadFailed = false;  // 있는 파일을 읽지 못했다(빈 글로 덮어쓰면 안 된다)
volatile uint32_t g_dirtySince = 0;  // 저장 뒤 첫 고침 시각(0 = 깨끗함)
volatile bool g_autoSending = false;  // 저절로 메모 앱에 보내는 중(상태 막대)
uint32_t g_autoGapFrom = 0;           // 이어 보내기 전 쉼의 시작(0 = 쉼 없음)
volatile bool g_wantDate = false;     // Ctrl+1 을 눌렀는데 시계를 몰랐다. 시계를 맞춘 뒤 날짜를 넣는다
volatile bool g_wantWave = false;     // Ctrl+9: 타이핑 파형을 다음 것으로(큰 고리가 바꾼다. 받기 작업은 Ack 를 늦추지 않는다)
volatile int g_wave = wave::DEFAULT_VARIANT;  // 타이핑 파형(wave.h). 0 = 칩 기본. NVS screen/wave 에 둔다
int64_t g_savedAt = 0;                // 지금 메모를 저장한 시각(UTC 초, 모르면 0). g_mu 를 쥐고 읽고 쓴다
std::string g_name;                   // 지금 메모의 파일 이름(01_회의록.txt). g_mu 를 쥐고 읽고 쓴다

uint32_t nowMs() { return (uint32_t)(esp_timer_get_time() / 1000); }

void logHeap(const char* when) {
  ESP_LOGI(TAG, "%s: 남은 RAM %u, 가장 큰 덩이 %u, 가장 적었을 때 %u", when,
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
           (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT),
           (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT));
}

struct Lock {
  Lock() { xSemaphoreTake(g_mu, portMAX_DELAY); }
  ~Lock() { xSemaphoreGive(g_mu); }
};

// ── 아래 ...Locked 함수는 g_mu 를 쥔 채 부른다 ──
// 저장 중에는 편집을 받지 않으므로(받기 작업이 잠금을 기다린다) 저장과 고침이 엇갈리지 않는다.

bool saveLocked() {
  // 읽기만 하는 메모(한도보다 큼 · 읽지 못함)는 쓰지 않는다. 저장할 것이 없는 것으로 본다:
  // 실패로 돌려주면 잠 · 메모 넘기기가 모두 막힌다.
  if (g_readOnly) return true;
  if (!g_ed->modified()) return true;
  const std::string text = g_ed->utf8();
  bool ok = store::save(g_fileNo, text);
  if (ok) {
    g_ed->markSaved();
    g_dirtySince = 0;
    wifisync::noteSaved(g_fileNo, text);
    g_savedAt = (int64_t)time(nullptr);  // 시계를 못 맞췄으면 작은 값(맨 위 줄에 "시계 없음")
  }
  // 첫 단어가 바뀌었으면 이름도 바뀌었다. 이름만 바뀌고 쓰기가 실패할 수도 있어 늘 다시 읽는다.
  g_name = store::nameOf(g_fileNo);
  g_saveFailed = !ok;
  return ok;
}

void openFileLocked(int n) {
  std::string text;
  bool failed = false;
  bool cut = false;
  if (!store::load(n, text, MAX_FILE_BYTES, &cut)) {
    text.clear();
    cut = false;
    failed = store::exists(n);  // 없는 파일이면 빈 메모로 시작한다. 있는데 못 읽었으면 저장을 막는다
  }
  g_loadFailed = failed;
  const bool whole = g_ed->load(text);
  g_readOnly = !whole || cut || failed;
  if (cut) ESP_LOGW(TAG, "메모 %d 가 %u 바이트를 넘어 앞만 읽었다(읽기만)", n, (unsigned)MAX_FILE_BYTES);
  g_saveFailed = false;
  g_dirtySince = 0;
  g_fileNo = n;
  g_name = store::nameOf(n);
  g_savedAt = store::savedAt(n);
  store::setLastOpened(n);
  screen::requestFull();
  ESP_LOGI(TAG, "메모 %d 엶: %u자%s", n, (unsigned)g_ed->length(), g_readOnly ? "(읽기만)" : "");
}

// Ctrl+1: 커서 자리에 오늘 날짜(2026-12-03)를 넣는다. 시계를 못 맞췄으면 넣지 않는다(맨 위 줄에 "시계 없음").
void insertDateLocked() {
  if (g_readOnly) return;
  const int64_t now = (int64_t)time(nullptr);
  if (!clocktext::valid(now)) {
    g_wantDate = true;  // 큰 고리가 Wi-Fi 로 시각을 받은 뒤 넣는다(syncClock). 못 받으면 넣지 않는다
    return;
  }
  const std::vector<uint32_t> cps = editor::decodeUtf8(clocktext::dateOf(now));
  g_ed->apply(cps.data(), (int)cps.size(), (uint8_t)input::Command::None, 0, 0, 0);
  if (g_ed->modified() && g_dirtySince == 0) g_dirtySince = nowMs();
}

// 파일 단축키. 받기 작업 안에서, 그 편집의 Ack 를 보내기 전에 처리한다
// → 뒤따라 친 글자는 반드시 새 파일에 들어간다.
void handleLocked(editor::Editor::Action a) {
  using A = editor::Editor::Action;
  if (a == A::InsertDate) {
    insertDateLocked();
    return;
  }
  if (a == A::Save) {
    saveLocked();
    return;
  }
  if (!saveLocked()) return;  // 저장이 안 되면 다른 메모로 가지 않는다
  if (a == A::NewFile) {
    int n = store::newNumber();
    if (n <= g_fileNo) n = g_fileNo + 1;
    g_ed->load("");
    g_readOnly = false;
    g_loadFailed = false;
    g_dirtySince = 0;
    g_fileNo = n;
    if (store::save(n, "")) wifisync::noteSaved(n, "");
    g_savedAt = (int64_t)time(nullptr);
    g_name = store::nameOf(n);
    store::setLastOpened(n);
    screen::requestFull();
    return;
  }
  std::vector<int> files = store::list();
  if (files.empty()) return;
  auto it = std::find(files.begin(), files.end(), (int)g_fileNo);
  int idx = it == files.end() ? 0 : (int)(it - files.begin());
  int count = (int)files.size();
  if (a == A::NextFile) idx = (idx + 1) % count;
  if (a == A::PrevFile) idx = (idx + count - 1) % count;
  openFileLocked(files[(size_t)idx]);
}

// 글을 바꾸지 않는 명령인가(읽기만 하는 메모에서도 된다): 커서 옮기기, 단축키(Ctrl+S · Ctrl+N).
// Ctrl+PageUp/PageDown(앞뒤 메모)도 PageUp/PageDown 으로 온다.
bool keepsText(uint8_t cmd) {
  using C = input::Command;
  const C c = (C)cmd;
  return c == C::Left || c == C::Right || c == C::Up || c == C::Down || c == C::Home || c == C::End ||
         c == C::PageUp || c == C::PageDown || c == C::Shortcut;
}

int loadWave() {
  nvs_handle_t h;
  uint8_t v = wave::DEFAULT_VARIANT;  // 고른 적이 없으면
  if (nvs_open("screen", NVS_READONLY, &h) == ESP_OK) {
    nvs_get_u8(h, "wave", &v);
    nvs_close(h);
  }
  return v < wave::COUNT ? (int)v : wave::DEFAULT_VARIANT;
}

void saveWave(int v) {
  nvs_handle_t h;
  if (nvs_open("screen", NVS_READWRITE, &h) != ESP_OK) return;
  nvs_set_u8(h, "wave", (uint8_t)v);
  nvs_commit(h);
  nvs_close(h);
}

// 편집 하나를 메모에 넣는다(받기 작업에서).
void applyEdit(const memolink::Packet& p) {
  Lock l;
  editor::Editor::Action a;
  if (g_readOnly) {
    // 읽기만 하는 메모: 글과 지우기는 받지 않는다(저장하지 못할 글을 화면에만 보이면 안 된다).
    // 커서 옮기기와 파일 단축키(새 메모 · 앞뒤 메모)는 된다.
    // 위 · 아래에 붙은 조합 키(항목 옮기기)는 뗀다. 저장은 안 되지만 화면의 순서가 바뀌어 보인다.
    const bool upDown = p.cmd == (uint8_t)input::Command::Up || p.cmd == (uint8_t)input::Command::Down;
    a = g_ed->apply(nullptr, 0, keepsText(p.cmd) ? p.cmd : (uint8_t)input::Command::None, p.shortcut,
                    upDown ? 0 : p.modifiers, 0);
  } else {
    a = g_ed->apply(p.text, p.textLen, p.cmd, p.shortcut, p.modifiers, p.preedit);
  }
  ++g_editCount;
  g_lastEditMs = nowMs();
  if (g_ed->modified() && g_dirtySince == 0) g_dirtySince = nowMs();
  if (a != editor::Editor::Action::None) handleLocked(a);
}

// 받기 작업에서 불린다. 이 함수가 끝나야 Ack 가 나간다.
void onPacket(const memolink::Packet& p) {
  // 책을 읽는 동안 키보드로 글을 치면 메모로 돌아간다(친 글은 아래에서 메모에 들어간다)
  if (p.type == memolink::PacketType::Edit && reader::active()) reader::requestClose();
  if (p.type == memolink::PacketType::Edit && wifimenu::active()) {
    wifimenu::feed(p);  // Wi-Fi 화면이 열린 동안 키는 메뉴로 간다
    return;
  }
  const hotkey::Key hk = hotkey::of(p);
  if (hk == hotkey::Key::Wifi) {
    // Stick 은 Ctrl+W 앞에서 조합 중인 글자(예: 함)를 확정해 같은 꾸러미에 싣는다. 그 글자는 메모에 넣고 메뉴를 연다.
    if (p.textLen > 0) {
      memolink::Packet q = p;
      q.cmd = (uint8_t)input::Command::None;
      q.shortcut = 0;
      q.modifiers = 0;
      applyEdit(q);
      screen::kick();
    }
    wifimenu::requestOpen();
    return;
  }
  if (hk == hotkey::Key::Wave || hk == hotkey::Key::Refresh) {
    // 함께 온 확정 글자는 메모에 넣는다(Ctrl+W 와 같다)
    if (p.textLen > 0) {
      memolink::Packet q = p;
      q.cmd = (uint8_t)input::Command::None;
      q.shortcut = 0;
      q.modifiers = 0;
      applyEdit(q);
    }
    if (hk == hotkey::Key::Wave) {
      g_wantWave = true;
      screen::kick();
    } else {
      screen::requestFull();  // Ctrl+R: 지금 잔상을 지운다(반 갱신 약 1.5초)
    }
    return;
  }
  if (p.type == memolink::PacketType::Edit) applyEdit(p);
  screen::kick();
}

// 받기 작업(Stick)과 키 작업(바로 붙은 키보드)이 함께 부른다. Wi-Fi 화면 · 책 화면 청하기가 겹치지 않게 하나씩.
void onPacketSerial(const memolink::Packet& p) {
  xSemaphoreTake(g_pktMu, portMAX_DELAY);
  onPacket(p);
  xSemaphoreGive(g_pktMu);
}

void keyinSink(const memolink::Packet& p, void*) { onPacketSerial(p); }

// 키 작업: 바로 붙은 BLE 키보드의 보고서를 한글 조합 · 되풀이를 거쳐 편집으로 바꾼다(Stick 의 inputTask 와 같다).
// 키 하나를 처리하는 동안 g_keyMu 를 쥔다. 큰 고리가 저장 · 보내기 · 잠 동안 g_keyMu 를 쥐면 키는 줄에서 기다린다.
void keyTask(void*) {
  static keyin::Pipeline pl(keyinSink, nullptr);  // 작업 쌓기를 아끼려고 정적으로 둔다
  for (;;) {
    xSemaphoreTake(g_keyMu, portMAX_DELAY);
    const uint32_t wait = pl.tick(nowMs());
    xSemaphoreGive(g_keyMu);
    TickType_t ticks = portMAX_DELAY;
    if (wait != keyin::NO_WAIT) ticks = pdMS_TO_TICKS(wait) > 0 ? pdMS_TO_TICKS(wait) : 1;
    kbd::Item it;
    if (xQueueReceive(g_keyQ, &it, ticks) != pdTRUE) continue;
    xSemaphoreTake(g_keyMu, portMAX_DELAY);
    switch (it.kind) {
      case kbd::ItemKind::Report: pl.report(it.mod, it.keys, nowMs()); break;
      case kbd::ItemKind::Disconnected: pl.disconnected(); break;
      case kbd::ItemKind::Commit: pl.commit(); break;
    }
    const bool ko = pl.ko(), caps = pl.caps();
    xSemaphoreGive(g_keyMu);
    if (ko != g_keyKo || caps != g_keyCaps) {
      g_keyKo = ko;
      g_keyCaps = caps;
      screen::kick();
    }
  }
}

// 키 받기를 멈춘다 · 다시 한다(두 길 모두). 멈춘 동안 Stick 은 편집을 들고 있고, 바로 붙은 키보드의 키는 줄에서 기다린다.
// 같은 작업(큰 고리)에서 짝을 맞춰 부른다.
void pauseInput(bool on) {
  radio::pause(on);
  if (on) {
    xSemaphoreTake(g_keyMu, portMAX_DELAY);
  } else {
    xSemaphoreGive(g_keyMu);
  }
}

bool saveNow() {
  bool ok;
  {
    Lock l;
    ok = saveLocked();
  }
  screen::kick();
  return ok;
}

bool composing() {
  Lock l;
  return g_ed->preedit() != 0;
}

// 단추로 저장 · 잠 · 메모 넘기기 · 화면 넘기기, 저절로 메모 앱 보내기를 하기 전에 부른다(큰 고리에서만).
// 조합 중인 글자(예: 함)는 Stick 의 입력기가 쥐고 있어 저장되지 않는다. 그래서 Stick 에 확정을 청하고,
// 확정 글자가 받기 작업을 거쳐 글에 들어올 때까지 기다린다(paperdiy-memo/docs/2026-12-03-commit-request.md).
//   - 받기 작업이 g_mu 를 쥐고 글을 고치므로 g_mu 를 쥔 채 부르지 않는다.
//   - radio::pause 보다 먼저 부른다. 멈춘 뒤에는 확정 글자를 받지 못한다.
// 1초 안에 안 오면(Stick 꺼짐 · 멀리 있음) false. 그 글자는 Stick 이 쥐고 있다.
bool finishComposing() {
  if (!composing()) return true;
  const uint32_t start = nowMs();
  uint32_t askedAt = 0;
  bool asked = false;
  while (nowMs() - start < COMMIT_WAIT_MS) {
    if (!asked || nowMs() - askedAt >= COMMIT_RETRY_MS) {
      radio::requestCommit();
      if (g_keyQ) {  // 바로 붙은 키보드의 조합 글자도 확정한다(두 길 가운데 조합 중인 쪽이 답한다)
        kbd::Item it;
        memset(&it, 0, sizeof(it));
        it.kind = kbd::ItemKind::Commit;
        xQueueSend(g_keyQ, &it, 0);
      }
      askedAt = nowMs();
      asked = true;
    }
    vTaskDelay(pdMS_TO_TICKS(10));
    if (!composing()) {
      ESP_LOGI(TAG, "조합 확정 받음(%u ms)", (unsigned)(nowMs() - start));
      return true;
    }
  }
  ESP_LOGW(TAG, "조합 확정: %u ms 안에 답이 없다", (unsigned)COMMIT_WAIT_MS);
  return false;
}

void statusOf(screen::Status* st) {
  bool modified, full;
  size_t len;
  std::string name, title;
  int64_t savedAt;
  {
    Lock l;
    title = g_ed->title(TITLE_CHARS);  // 첫 문단이 긴 메모에서 통째로 복사하지 않게
    savedAt = g_savedAt;
    modified = g_ed->modified();
    full = g_ed->full();
    len = g_ed->length();
    name = g_name;
  }
  // 아직 저장하지 않은 메모(처음 켠 기기)는 번호만 보인다
  if (name.empty()) name = memoname::fileNameOf((int)g_fileNo, "");
  const char* state = g_loadFailed ? "읽지 못함(저장 안 함)" : g_readOnly ? "너무 커서 읽기만"
                      : g_saveFailed ? "저장 실패" : (modified ? "고침" : "저장됨");
  char sync[32];
  if (g_autoSending) {
    snprintf(sync, sizeof(sync), "앱 보내는 중");
  } else {
    wifisync::statusText(sync, sizeof(sync));
  }
  const radio::Info ri = radio::info();
  statustext::Input in;
  in.paired = ri.paired;
  in.recent = ri.recent;
  in.ko = (ri.peerFlags & memolink::FLAG_KO) != 0;
  in.caps = (ri.peerFlags & memolink::FLAG_CAPS) != 0;
  in.keyboard = (ri.peerFlags & memolink::FLAG_KEYBOARD) != 0;
  in.stickBattery = ri.peerBattery;  // 255 = 모름 → --%
  in.paperBattery = g_ownBattery;    // -1 = 모름 → --%
  in.name = name;
  in.state = state;
  in.length = len;
  in.full = full;
  in.sync = sync;
  in.device = "X4";
  const kbd::State ks = kbd::info().state;
  in.direct = ks == kbd::State::Ready;  // BLE 키보드가 X4 에 바로 붙어 있다
  // 기억한 BLE 키보드가 쉬는 중(Craft 는 잠시 안 치면 스스로 끊는다). 키를 누르면 다시 붙는다
  in.directBonded = ks == kbd::State::Waiting || ks == kbd::State::Securing || ks == kbd::State::Discovering;
  const bool stickLinked = ri.paired && ri.recent;
  if (in.direct || (in.directBonded && !stickLinked)) {
    in.ko = g_keyKo;  // 바로 붙는 키보드의 한/영(끊겨도 그대로 남는다)
    in.caps = g_keyCaps;
  }
  const statustext::Output o = statustext::compose(in);
  const int wv = g_wave;
  if (wv != wave::DEFAULT_VARIANT) {
    snprintf(st->left, sizeof(st->left), "파형 %d · %s", wv, o.left.c_str());  // 기본이 아닌 파형을 쓰는 중
  } else {
    snprintf(st->left, sizeof(st->left), "%s", o.left.c_str());
  }
  snprintf(st->stick, sizeof(st->stick), "%s", o.stick.c_str());
  snprintf(st->paper, sizeof(st->paper), "%s", o.paper.c_str());
  snprintf(st->lang, sizeof(st->lang), "%s", o.lang.c_str());
  snprintf(st->keyboard, sizeof(st->keyboard), "%s", o.keyboard.c_str());
  snprintf(st->title, sizeof(st->title), "%s", title.empty() ? "제목 없음" : title.c_str());
  snprintf(st->saved, sizeof(st->saved), "%s", clocktext::savedLabel((int64_t)time(nullptr), savedAt).c_str());
  st->stickLevel = o.stickLevel;
  st->paperLevel = o.paperLevel;
}

// 저장하고 깊은 잠에 든다. 저장이 안 되면 자지 않는다(상태 막대에 "저장 실패").
// 잠 화면은 전자종이라 잠든 뒤에도 남는다. 전원 단추로 깨면 새로 켜져 마지막 메모를 연다.
void sleepNow(bool idle) {
  finishComposing();  // 조합 중인 글자를 먼저 받는다(받기를 멈추기 전에)
  // 받기를 멈춘다. 멈춘 뒤 온 편집은 Ack 가 없어 Stick 이 들고 있다.
  pauseInput(true);
  if (!saveNow()) {
    pauseInput(false);
    return;
  }
  ESP_LOGI(TAG, "잠: %s", idle ? "5분 동안 쓰지 않음" : "전원 단추");
  // 잠 화면 맨 아래 막대 글. 2026-12-04 사용자: 공개판이라 영어로.
  screen::showOff(idle ? "Asleep after 5 min idle · Saved · Press power to wake"
                       : "Saved · Press power to wake",
                  off_art_start, (size_t)(off_art_end - off_art_start));
  esp_now_deinit();
  esp_wifi_stop();
  board::deepSleep();
}

// 저절로 메모 앱에 보낸다: 받기를 멈추고, 저장하고, 아는 Wi-Fi 로 보낸 뒤 받기를 다시 한다.
// 멈춘 동안 친 글은 수신기가 들고 있다가 다시 보낸다.
void autoSend() {
  finishComposing();  // 1분 쉰 뒤라 낱자가 갈릴 걱정은 없다
  pauseInput(true);
  if (saveNow()) {
    g_autoSending = true;
    screen::kick();
    logHeap("보내기 앞");
    wifisync::Report r = wifisync::sendAuto();
    g_autoSending = false;
    g_autoGapFrom = r.more ? (nowMs() | 1) : 0;  // 남은 것은 잠깐 쉰 뒤 이어서
    char buf[128];
    ESP_LOGI(TAG, "저절로 보내기: %s", wifisync::describe(r, buf, sizeof(buf)));
    logHeap("보내기 뒤");
  } else {
    wifisync::markFailure();  // 저장이 안 되면 10분 뒤에 다시(곧바로 되풀이하지 않게)
  }
  pauseInput(false);
  screen::kick();
}

// 시계를 맞춘다: 아는 Wi-Fi 로 메모 앱 서버에 물어 답 머리말의 시각을 받는다(안 보낸 메모도 함께 간다).
// X4 에는 시계 칩이 없어 켤 때마다 시각을 모른다. Ctrl+1 로 불렸으면 맞춘 뒤 날짜를 넣는다.
void syncClock() {
  finishComposing();
  pauseInput(true);
  if (saveNow()) {
    g_autoSending = true;
    screen::kick();
    wifisync::Report r = wifisync::sendAuto(true);
    g_autoSending = false;
    char buf[128];
    ESP_LOGI(TAG, "시계 맞추기: %s, 시계 %s", wifisync::describe(r, buf, sizeof(buf)),
             clocktext::valid((int64_t)time(nullptr)) ? "맞춤" : "못 맞춤");
  }
  if (g_wantDate) {
    g_wantDate = false;
    if (clocktext::valid((int64_t)time(nullptr))) {
      Lock l;
      insertDateLocked();
    }
  }
  pauseInput(false);
  screen::kick();
}

// 단추로 앞 · 다음 메모를 연다(지금 메모는 저장한다).
void openByButton(editor::Editor::Action a) {
  finishComposing();  // 안 하면 Stick 이 쥔 글자가 다음 키와 함께 새 메모에 들어간다
  {
    Lock l;
    handleLocked(a);
  }
  screen::kick();
}

// 단추로 한 화면 위 · 아래(커서도 함께 간다). 읽기만 하는 메모에서도 된다.
void pageByButton(bool down) {
  finishComposing();  // 조합 글자를 둔 채 커서를 옮기면 글자가 엉뚱한 자리에 들어간다
  {
    Lock l;
    g_ed->apply(nullptr, 0, (uint8_t)(down ? input::Command::PageDown : input::Command::PageUp), 0, 0, 0);
  }
  screen::kick();
}

// 책 읽기 화면. 메모를 먼저 저장한다. 닫히면 메모 화면을 다시 그린다.
void openReader() {
  finishComposing();
  // 저장이 안 되면 열지 않는다(상태 막대에 "저장 실패"가 보인다). 읽는 동안에는 저절로 저장이 멈춘다.
  if (!saveNow()) {
    ESP_LOGW(TAG, "저장이 안 되어 책 화면을 열지 않는다");
    return;
  }
  reader::Hooks h;
  h.status = statusOf;
  h.sleep = sleepNow;
  h.idleMs = AUTO_OFF_MS;
  reader::run(g_font, h);
  screen::resume();
}

// BLE 키보드 짝짓기 화면(Confirm 2초). 마우스 없이 X4 단추와 키보드만으로 끝난다.
//   찾기 → 붙기 → 화면의 숫자 6자리를 키보드로 치고 Enter → 끝. Back 이면 그만둔다. 2분이 지나도 그만둔다.
void pairKeyboard() {
  if (kbd::info().state == kbd::State::Off) {
    screen::showMessage("블루투스를 켜지 못했습니다.", "Stick 으로 키보드를 쓰십시오.");
    vTaskDelay(pdMS_TO_TICKS(PAIR_DONE_MS));
    screen::resume();
    return;
  }
  finishComposing();
  saveNow();
  kbd::startPairing();
  const uint32_t start = nowMs();
  kbd::State shown = kbd::State::Off;
  uint32_t shownKey = 0;
  int shownFails = -1;
  bool begun = false;  // startPairing 이 호스트 작업에 닿았다
  for (;;) {
    const kbd::Info i = kbd::info();
    if (i.pairing) begun = true;
    if (begun && !i.pairing) {
      if (i.paired) {
        ESP_LOGI(TAG, "키보드 짝짓기 끝");
        screen::showMessage("키보드가 붙었습니다.", "이제 바로 쓰면 됩니다.");
        vTaskDelay(pdMS_TO_TICKS(PAIR_DONE_MS));
      }
      break;
    }
    if (i.state != shown || i.passkey != shownKey || i.fails != shownFails) {
      shown = i.state;
      shownKey = i.passkey;
      shownFails = i.fails;
      char key[16];
      snprintf(key, sizeof(key), "%06u", (unsigned)i.passkey);
      const char* name = i.name[0] ? i.name : "이름 없는 키보드";
      const char* fails = i.fails > 0 ? "숫자가 맞지 않았거나 끊겼습니다. 다시 찾습니다." : "";
      if (i.state == kbd::State::Passkey) {
        const char* lines[] = {"키보드로 이 숫자를 치고 Enter 를 누르십시오.", "", key, "", name, "",
                               "Back 단추: 그만두기"};
        screen::showLines(lines, 7);
      } else if (i.state == kbd::State::Connecting || i.state == kbd::State::Securing ||
                 i.state == kbd::State::Discovering) {
        const char* lines[] = {"키보드에 붙는 중입니다.", "", name, "", "Back 단추: 그만두기"};
        screen::showLines(lines, 5);
      } else {
        const char* lines[] = {"BLE 키보드를 찾고 있습니다.", "",
                               "키보드를 짝짓기 상태로 두십시오.",
                               "Craft: Easy-Switch 단추를 3초 누릅니다.", "", fails,
                               "Back 단추: 그만두기"};
        screen::showLines(lines, 7);
      }
    }
    board::Event e;
    if (board::nextEvent(&e, pdMS_TO_TICKS(200)) && e.kind == board::Kind::Press && e.button == board::Button::Back) {
      ESP_LOGI(TAG, "키보드 짝짓기 그만둠(Back)");
      kbd::stopPairing();
      break;
    }
    if (nowMs() - start > PAIR_SCREEN_MS) {
      ESP_LOGI(TAG, "키보드 짝짓기 그만둠(2분)");
      kbd::stopPairing();
      break;
    }
  }
  screen::resume();
}

void onButton(const board::Event& e) {
  using B = board::Button;
  if (e.kind == board::Kind::Press) {
    switch (e.button) {
      case B::Left: openByButton(editor::Editor::Action::PrevFile); break;
      case B::Right: openByButton(editor::Editor::Action::NextFile); break;
      case B::Up: pageByButton(false); break;
      case B::Down: pageByButton(true); break;
      case B::Confirm:
        finishComposing();
        saveNow();
        screen::requestFull();  // 잔상 지우기(전에는 Back 이 했다)
        break;
      case B::Back: openReader(); break;
      default: break;
    }
  } else if (e.kind == board::Kind::Release && e.button == B::Power) {
    sleepNow(false);  // 떼었을 때 잔다(누른 채 자면 곧바로 깬다)
  } else if (e.kind == board::Kind::Long && e.button == B::Confirm) {
    pairKeyboard();  // 누를 때 이미 저장했다. 2초 누르고 있으면 짝짓기
  }
}

// 저장 칸을 열지 못했다. 스스로 포맷하지 않는다(메모가 지워진다). Confirm 을 5초 누른 뒤 떼야 새로 만든다.
[[noreturn]] void storageFailed() {
  const char* lines[] = {"저장 칸을 열지 못했습니다.", "", "껐다 켜도 같으면 USB 로 기록을 보십시오.",
                         "메모를 모두 지우고 새로 만들려면", "Confirm 단추를 5초 누른 뒤 뗍니다."};
  screen::showLines(lines, 5);
  for (;;) {
    board::Event e;
    if (!board::nextEvent(&e, portMAX_DELAY)) continue;
    if (e.button == board::Button::Confirm && e.kind == board::Kind::Release && e.heldMs >= FORMAT_HOLD_MS) {
      screen::showMessage("저장 칸을 새로 만듭니다.", "잠시 기다리십시오.");
      store::format();
      esp_restart();
    }
  }
}

}  // namespace

extern "C" void app_main() {
  ESP_LOGI(TAG, "시작. 깨운 까닭 %d, 켜진 까닭 %d", (int)esp_sleep_get_wakeup_cause(), (int)esp_reset_reason());
  esp_err_t err = nvs_flash_init();
  if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_ERROR_CHECK(nvs_flash_erase());
    err = nvs_flash_init();
  }
  ESP_ERROR_CHECK(err);
  ESP_ERROR_CHECK(esp_netif_init());
  ESP_ERROR_CHECK(esp_event_loop_create_default());
  ESP_ERROR_CHECK(board::init());

  const bool fontOk = g_font.load(font_start, (size_t)(font_end - font_start));
  if (!g_statusFont.load(status_font_start, (size_t)(status_font_end - status_font_start))) {
    ESP_LOGW(TAG, "상태 글꼴(hmf19.bin)을 읽지 못했다");
  }
  ESP_ERROR_CHECK(screen::init(&g_font, &g_statusFont));
  g_wave = loadWave();
  screen::setWave(g_wave);
  if (!fontOk) {
    ESP_LOGE(TAG, "글꼴을 읽지 못했다");  // 글꼴이 없으면 화면에 쓸 수도 없다
    for (;;) vTaskDelay(portMAX_DELAY);
  }
  if (store::mount() != ESP_OK) storageFailed();

  g_mu = xSemaphoreCreateMutex();
  // 항목은 단계마다 INDENT_STEP 만큼 들어가고, 글머리표 자리(BULLET_SPACE)만큼 더 들어간다
  g_ed = new editor::Editor(g_metrics, screen::textWidth(), screen::rows(g_font), MAX_CHARS,
                            editor::Editor::Indent(screen::INDENT_STEP, screen::BULLET_SPACE));

  // 이름이 글과 맞지 않는 파일(저장 도중 꺼진 것)을 바로잡는다
  memofiles::Fix fix = store::normalize();
  ESP_LOGI(TAG, "이름 바로잡기: 바꿈 %d, 같은 번호 둘 %d, 실패 %d, 임시 파일 지움 %d", fix.renamed, fix.duplicates,
           fix.failed, fix.tempRemoved);

  // 마지막에 쓰던 메모를 연다(없으면 1번)
  std::vector<int> files = store::list();
  int n = store::lastOpened();
  if (std::find(files.begin(), files.end(), n) == files.end()) n = files.empty() ? 1 : files.back();
  {
    Lock l;
    openFileLocked(n);
  }
  g_ownBattery = board::batteryPercent();
  logHeap("메모 엶");

  // 메모 앱 보내기(Wi-Fi). 기본 STA 인터페이스는 radio::start 의 esp_wifi_init 앞에 있어야 IP 를 받는다
  esp_netif_create_default_wifi_sta();
  wifisync::begin(MAX_FILE_BYTES);
  wifimenu::begin(saveNow);
  g_pktMu = xSemaphoreCreateMutex();
  g_keyMu = xSemaphoreCreateMutex();
  g_keyQ = xQueueCreate(KEY_QUEUE_LEN, sizeof(kbd::Item));
  ESP_ERROR_CHECK(radio::start(onPacketSerial));
  // 그리기 작업은 받기 뒤에 띄운다: 상태 막대가 radio::info() 를 부르는데, 받기의 잠금은 radio::start 가 만든다.
  ESP_ERROR_CHECK(screen::start(g_ed, g_mu, statusOf));
  logHeap("받기 시작");
  // BLE 키보드 바로 받기. Wi-Fi 뒤에 켠다(무선을 나눠 쓴다). 못 켜도 Stick 길은 그대로 돈다
  xTaskCreate(keyTask, "keyin", 8192, nullptr, 5, nullptr);  // 받기 작업(8192)과 같은 편집 · 저장 길을 탄다
  if (kbd::start(g_keyQ) != ESP_OK) ESP_LOGW(TAG, "BLE 키보드를 받지 못한다(Stick 길만 쓴다)");
  logHeap("블루투스 시작");

  uint32_t lastBattery = nowMs();
  uint32_t lastButtonMs = nowMs();  // 마지막 단추(또는 켠 때). 저절로 잠의 기준
  uint32_t clockTriedMs = 0;        // 시계 맞추기를 마지막에 해 본 때(0 = 아직 안 함)
  uint32_t lastChannelCheck = 0;
  bool channelOk = true;
  uint32_t lastTry = 0;  // 저장이 실패하면(칸 부족 등) 10초마다만 다시 해 본다
  bool usb = board::usbConnected();
  radio::setLocal(0, g_ownBattery < 0 ? memolink::BATTERY_UNKNOWN : (uint8_t)g_ownBattery);
  static const syncplan::Timing timing = syncplan::Timing();
  for (;;) {
    // 단추: 처음 것은 LOOP_MS 까지 기다리고, 쌓인 것은 모두 처리한다
    board::Event e;
    for (bool got = board::nextEvent(&e, pdMS_TO_TICKS(LOOP_MS)); got; got = board::nextEvent(&e, 0)) {
      onButton(e);
      lastButtonMs = nowMs();  // 뒤에 둔다: 책 화면(Back)에서 오래 읽고 돌아오자마자 잠들지 않게
    }

    if (wifisync::takeClockSet()) screen::kick();  // 맨 위 줄의 "시계 없음" 을 고친다
    if (g_wantWave) {
      g_wantWave = false;
      g_wave = (g_wave + 1) % wave::COUNT;
      saveWave(g_wave);
      screen::setWave(g_wave);  // 다음 그림은 반 갱신(잔상 없이 견주게)
    }
    // 시계 맞추기: 켠 뒤 15초 동안 키가 없을 때 한 번, 또는 Ctrl+1(날짜 넣기)을 눌렀을 때.
    // 다시 해 보기는 1분에 한 번까지.
    if (!clocktext::valid((int64_t)time(nullptr)) && !wifimenu::active()) {
      const bool idle = clockTriedMs == 0 && nowMs() - g_lastEditMs >= CLOCK_IDLE_MS && nowMs() >= CLOCK_IDLE_MS;
      const bool asked = g_wantDate && (clockTriedMs == 0 || nowMs() - clockTriedMs >= CLOCK_RETRY_MS);
      if (idle || asked) {
        clockTriedMs = nowMs() | 1;
        syncClock();
      } else if (g_wantDate && clockTriedMs != 0) {
        g_wantDate = false;  // 방금 해 봤는데 안 됐다. 다음 Ctrl+1 은 1분 뒤에 다시 해 본다
      }
    }

    // 저절로 잠: 5분 동안 키도 단추도 없으면 저장하고 잔다. USB 가 꽂혀 있으면 자지 않는다.
    {
      const uint32_t lastEdit = g_lastEditMs;
      const uint32_t last = (int32_t)(lastEdit - lastButtonMs) > 0 ? lastEdit : lastButtonMs;
      if (!usb && !wifimenu::active() && nowMs() - last >= AUTO_OFF_MS) {
        sleepNow(true);
        lastButtonMs = nowMs();  // 저장이 안 돼 자지 못했으면 5분 뒤 다시
      }
    }

    bool modified;
    {
      Lock l;
      modified = g_ed->modified();
    }
    const uint32_t dirty = g_dirtySince;
    const bool due = nowMs() - g_lastEditMs >= AUTOSAVE_IDLE_MS || (dirty != 0 && nowMs() - dirty >= AUTOSAVE_MAX_MS);
    if (modified && due && !g_readOnly && (!g_saveFailed || nowMs() - lastTry >= 10000)) {
      lastTry = nowMs();
      saveNow();
    }

    {
      const uint32_t before = nowMs();
      wifimenu::poll();  // Ctrl+W 를 받았으면 Wi-Fi 화면(닫힐 때까지 여기서 돈다)
      if (nowMs() - before > 200) {
        // 메뉴가 열려 있던 동안 누른 단추는 버린다(닫힌 뒤 메모가 넘어가면 안 된다). 잠은 닫은 때부터 센다
        while (board::nextEvent(&e, 0)) {
        }
        lastButtonMs = nowMs();
      }
    }
    if (wifisync::hasKey() && !wifimenu::active() && (g_autoGapFrom == 0 || nowMs() - g_autoGapFrom >= AUTO_GAP_MS) &&
        syncplan::dueAuto(wifisync::pendingCount() > 0, nowMs(), g_lastEditMs, wifisync::lastFailMs(), timing)) {
      autoSend();
    }

    // Wi-Fi 를 쓴 뒤 채널이 어긋나 있으면 되돌린다(키보드 글이 오지 않는 것을 막는다)
    if (nowMs() - lastChannelCheck >= CHANNEL_CHECK_MS) {
      lastChannelCheck = nowMs();
      const bool ok = wifisync::ensureChannel();
      if (ok != channelOk) screen::kick();  // 상태 막대의 "수신 채널 이상"을 켜고 끈다
      channelOk = ok;
    }

    if (nowMs() - lastBattery >= BATTERY_EVERY_MS) {
      const int b = board::batteryPercent();
      const bool nowUsb = board::usbConnected();
      if (nowUsb != usb) ESP_LOGI(TAG, "USB %s", nowUsb ? "꽂힘" : "빠짐");
      usb = nowUsb;
      if (b != g_ownBattery) {
        g_ownBattery = b;
        radio::setLocal(0, b < 0 ? memolink::BATTERY_UNKNOWN : (uint8_t)b);
        screen::kick();
      }
      lastBattery = nowMs();
    }
  }
}
