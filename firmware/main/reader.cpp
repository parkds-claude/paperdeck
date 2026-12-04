#include "reader.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <vector>

#include "board.h"
#include "book.h"
#include "canvas.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_timer.h"
#include "nvs.h"
#include "view.h"

namespace reader {

namespace {

const char* TAG = "reader";
const char* PART_LABEL = "books";
const esp_partition_subtype_t PART_SUBTYPE = (esp_partition_subtype_t)0x40;  // partitions.csv 와 같다
const char* NVS_NS = "reader";
const int HALF_EVERY = 15;           // 빠른 갱신 이만큼 뒤에는 반 갱신(SUMI 기본값)
const uint32_t NO_BOOK_WAIT_MS = 10000;  // 책이 없다는 알림을 보이는 시간(단추를 누르면 바로 닫는다)

std::atomic<bool> s_active(false);
std::atomic<bool> s_close(false);

uint32_t nowMs() { return (uint32_t)(esp_timer_get_time() / 1000); }

bool readPart(void* ctx, uint32_t off, void* buf, size_t len) {
  return esp_partition_read(static_cast<const esp_partition_t*>(ctx), off, buf, len) == ESP_OK;
}

// 읽던 자리: "book" = 마지막 책, "p0" … = 책마다 쪽
void loadPlace(int count, int* bookOut, std::vector<int>& pages) {
  pages.assign((size_t)count, 0);
  *bookOut = 0;
  nvs_handle_t h;
  if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) return;
  uint8_t b = 0;
  if (nvs_get_u8(h, "book", &b) == ESP_OK && b < count) *bookOut = b;
  for (int i = 0; i < count; ++i) {
    char key[16];
    snprintf(key, sizeof(key), "p%d", i);
    uint32_t p = 0;
    if (nvs_get_u32(h, key, &p) == ESP_OK) pages[(size_t)i] = (int)p;
  }
  nvs_close(h);
}

void savePlace(int book, int page) {
  nvs_handle_t h;
  if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) return;
  char key[16];
  snprintf(key, sizeof(key), "p%d", book);
  nvs_set_u8(h, "book", (uint8_t)book);
  nvs_set_u32(h, key, (uint32_t)page);
  if (nvs_commit(h) != ESP_OK) ESP_LOGW(TAG, "읽던 자리를 적지 못했다");
  nvs_close(h);
}

void draw(const book::Shelf& shelf, int b, int k, const Hooks& hooks, bool fast) {
  std::vector<book::Line> lines;
  std::vector<editor::Editor::Row> rows;
  if (!shelf.page(b, k, lines)) {
    book::Line l;
    l.text = "이 쪽을 읽지 못했습니다.";
    l.hang = false;
    lines.assign(1, l);
  }
  for (const book::Line& l : lines) {
    editor::Editor::Row r;
    for (const char* p = l.text.c_str(); *p;) {
      uint32_t cp;
      p = canvas::nextCodePoint(p, &cp);
      r.cps.push_back(cp);
    }
    r.preeditCol = -1;
    r.cursorCol = -1;
    r.indent = l.hang ? view::INDENT_STEP : 0;
    r.bullet = false;
    rows.push_back(r);
  }
  view::Status st;
  memset(&st, 0, sizeof(st));
  hooks.status(&st);  // 전지 · 키보드 조각
  snprintf(st.title, sizeof(st.title), "%s", shelf.title(b).c_str());
  snprintf(st.saved, sizeof(st.saved), "%d / %d쪽", k + 1, shelf.pages(b));
  snprintf(st.left, sizeof(st.left), "책 %d/%d · 위아래 쪽 · 좌우 책 · Back 메모", b + 1, shelf.count());
  screen::showPage(st, rows, fast);
}

// 책이 없거나 맞지 않을 때: 알림을 보이고 단추를 기다린다
void noBooks(const char* why) {
  const char* lines[] = {"책이 없습니다.", "", why, "맥에서 x4-memo/tools/books.sh 로 넣습니다.",
                         "아무 단추나 누르면 메모로 돌아갑니다."};
  screen::showLines(lines, 5);
  const uint32_t from = nowMs();
  while (!s_close && nowMs() - from < NO_BOOK_WAIT_MS) {
    board::Event e;
    if (board::nextEvent(&e, pdMS_TO_TICKS(200)) && e.kind == board::Kind::Press) break;
  }
}

}  // namespace

bool active() { return s_active; }

void requestClose() { s_close = true; }

void run(const font::BitmapFont& body, const Hooks& hooks) {
  s_close = false;
  s_active = true;
  const esp_partition_t* part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, PART_SUBTYPE, PART_LABEL);
  book::Shelf shelf;
  if (!part) {
    ESP_LOGW(TAG, "books 칸이 없다(칸 표가 옛것)");
    noBooks("플래시에 책 칸이 없습니다.");
    s_active = false;
    return;
  }
  if (!shelf.open(readPart, (void*)part, (uint32_t)part->size, screen::rows(body), screen::textWidth())) {
    ESP_LOGW(TAG, "책 묶음을 열지 못했다: %s", shelf.error());
    noBooks(shelf.error());
    s_active = false;
    return;
  }

  int b = 0;
  std::vector<int> pages;
  loadPlace(shelf.count(), &b, pages);
  for (int i = 0; i < shelf.count(); ++i) {
    if (pages[(size_t)i] < 0 || pages[(size_t)i] >= shelf.pages(i)) pages[(size_t)i] = 0;  // 책이 바뀌었다
  }
  ESP_LOGI(TAG, "열기: 책 %d권, %d번 책 %d쪽", shelf.count(), b + 1, pages[(size_t)b] + 1);

  bool redraw = true, fast = false;
  int fastCount = 0;
  uint32_t lastButton = nowMs();
  while (!s_close) {
    if (redraw) {
      if (fast && fastCount >= HALF_EVERY) fast = false;
      fastCount = fast ? fastCount + 1 : 0;
      draw(shelf, b, pages[(size_t)b], hooks, fast);
      redraw = false;
    }
    board::Event e;
    if (!board::nextEvent(&e, pdMS_TO_TICKS(200))) {
      if (!board::usbConnected() && nowMs() - lastButton >= hooks.idleMs) {
        hooks.sleep(true);  // 저장이 안 되면 돌아온다. 그때는 다시 기다린다
        lastButton = nowMs();
      }
      continue;
    }
    lastButton = nowMs();
    if (e.kind == board::Kind::Release && e.button == board::Button::Power) {
      hooks.sleep(false);
      continue;
    }
    if (e.kind != board::Kind::Press) continue;
    int& k = pages[(size_t)b];
    switch (e.button) {
      case board::Button::Down:
        if (k + 1 < shelf.pages(b)) {
          ++k;
          savePlace(b, k);
          redraw = fast = true;
        }
        break;
      case board::Button::Up:
        if (k > 0) {
          --k;
          savePlace(b, k);
          redraw = fast = true;
        }
        break;
      case board::Button::Left:
      case board::Button::Right:
        if (shelf.count() > 1) {
          b = (b + (e.button == board::Button::Right ? 1 : shelf.count() - 1)) % shelf.count();
          savePlace(b, pages[(size_t)b]);
          redraw = true;
          fast = false;
        }
        break;
      case board::Button::Confirm:
        redraw = true;
        fast = false;
        break;
      case board::Button::Back:
        s_close = true;
        break;
      default:
        break;
    }
  }
  ESP_LOGI(TAG, "닫기: %d번 책 %d쪽", b + 1, pages[(size_t)b] + 1);
  s_active = false;
}

}  // namespace reader
