#include "wifi_menu.h"

#include <cstdio>
#include <string>
#include <vector>

#include "editor/Utf8.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "input/InputMethod.h"
#include "radio_rx.h"
#include "screen.h"
#include "wifi_store.h"
#include "wifi_sync.h"

namespace wifimenu {

namespace {

const char* TAG = "wifimenu";
const int QUEUE_LEN = 32;
const int MAX_LISTED = 5;          // 목록에 보이는 Wi-Fi 수
const size_t MAX_PASS = 63;        // WPA 비밀번호 한도
const int SSID_SHOWN = 20;         // 목록에서 이름은 20글자까지
const uint32_t IDLE_CLOSE_MS = 60000;
const uint32_t RESULT_MS = 10000;

SaveFn s_save = nullptr;
QueueHandle_t s_keys = nullptr;
volatile bool s_active = false;
volatile bool s_open = false;  // 열 차례(requestOpen 뒤, poll 전)

using C = input::Command;

struct Item {
  enum Kind { SendNow, Net, Rescan } kind;
  int seen;  // Net: seen 의 자리
};

// 키를 기다린다. 시간이 지나면 false.
bool waitKey(uint32_t ms, memolink::Packet& out) {
  return xQueueReceive(s_keys, &out, pdMS_TO_TICKS(ms)) == pdTRUE;
}

void drain() {
  memolink::Packet p;
  while (xQueueReceive(s_keys, &p, 0) == pdTRUE) {
  }
}

C cmdOf(const memolink::Packet& p) { return (C)p.cmd; }

// 화면에 보일 Wi-Fi 이름: 앞 n 글자, 넘치면 "…"
std::string shortName(const std::string& ssid, int n) {
  std::vector<uint32_t> cps = editor::decodeUtf8(ssid);
  if ((int)cps.size() <= n) return ssid;
  cps.resize((size_t)n);
  std::string out = editor::encodeUtf8(cps);
  return out + "…";
}

const char* signalOf(int rssi) {
  if (rssi >= -60) return "신호 강함";
  if (rssi >= -75) return "신호 보통";
  return "신호 약함";
}

void show(const std::vector<std::string>& lines, bool fast) {
  std::vector<const char*> p;
  for (const std::string& s : lines) p.push_back(s.c_str());
  screen::showLines(p.data(), (int)p.size(), fast);
}

// first: 메뉴를 처음 열 때는 메모 글의 잔상이 남지 않게 전체 갱신한다
std::vector<wifisync::Seen> scanNow(bool first) {
  show({"Wi-Fi 를 찾는 중입니다.", "", "잠시 기다리십시오."}, !first);
  radio::pause(true);
  std::vector<wifisync::Seen> seen = wifisync::scan();
  radio::pause(false);
  ESP_LOGI(TAG, "찾은 Wi-Fi %d", (int)seen.size());
  return seen;
}

// 결과를 보이고 키나 10초를 기다린다.
void showResult(const std::vector<std::string>& lines) {
  std::vector<std::string> all = lines;
  all.push_back("");
  all.push_back("아무 키나 누르면 메모로 돌아갑니다.");
  show(all, false);
  memolink::Packet p;
  waitKey(RESULT_MS, p);
}

// 비밀번호를 받는다. Esc 면 false.
bool askPassword(const std::string& ssid, std::string& pass) {
  pass.clear();
  bool koHint = false;
  for (;;) {
    std::string masked;
    if (pass.empty()) {
      masked = "(비밀번호를 치십시오)";
    } else {
      masked.assign(pass.size() - 1, '*');
      masked += pass.back();  // 마지막 글자만 보인다(잘못 쳤는지 알게)
    }
    std::vector<std::string> lines = {shortName(ssid, SSID_SHOWN) + " 비밀번호", "", masked, "",
                                      "Enter 는 붙기, Esc 는 뒤로, Backspace 는 지우기"};
    if (koHint) lines.push_back("영문으로 바꾸십시오(한/영 키). 한글은 받지 않습니다.");
    show(lines, true);

    memolink::Packet p;
    if (!waitKey(IDLE_CLOSE_MS, p)) return false;
    // 밀린 키를 모두 처리한 뒤 한 번만 그린다
    do {
      const C c = cmdOf(p);
      if (c == C::Escape) return false;
      if (c == C::Enter) {
        if (!pass.empty()) return true;
        continue;
      }
      if (c == C::Backspace && !pass.empty()) pass.pop_back();
      for (int i = 0; i < p.textLen && i < 4; ++i) {
        const uint32_t cp = p.text[i];
        if (cp >= 0x20 && cp <= 0x7E) {
          if (pass.size() < MAX_PASS) pass += (char)cp;
        } else {
          koHint = true;
        }
      }
      if (p.preedit != 0) koHint = true;
    } while (waitKey(0, p));
  }
}

// 그 Wi-Fi 로 붙어 보낸다. 붙었으면 기억한다.
wifisync::Report sendVia(const std::string& ssid, const std::string& pass) {
  show({shortName(ssid, SSID_SHOWN) + " 에 붙는 중입니다.", "", "메모를 보냅니다. 30초쯤 걸립니다."}, true);
  radio::pause(true);
  if (s_save) s_save();
  wifisync::Report r = wifisync::send(ssid, pass);
  radio::pause(false);
  if (r.what != wifisync::Outcome::ConnectFailed && r.what != wifisync::Outcome::NoKey) {
    wifistore::remember(ssid, pass);
  }
  return r;
}

void showReport(const wifisync::Report& r) {
  char buf[128];
  std::vector<std::string> lines = {wifisync::describe(r, buf, sizeof(buf))};
  if (r.left > 0) lines.push_back("아직 안 보낸 메모 " + std::to_string(r.left) + "개.");
  if (r.what == wifisync::Outcome::ConnectFailed) {
    lines.push_back("아이폰 핫스팟이면 호환성 최대화를 켜십시오.");
  } else if (r.what == wifisync::Outcome::NoInternet) {
    lines.push_back("로그인 화면이 뜨는 Wi-Fi 는 쓸 수 없습니다.");
  } else if (r.what == wifisync::Outcome::NotesFailed) {
    lines.push_back("맥 메모 앱의 허락을 확인하십시오.");
  }
  showResult(lines);
}

// 고른 Wi-Fi 로 보낸다. 아는 Wi-Fi 가 붙지 않으면 비밀번호를 다시 묻는다. 뒤로 가면 false.
bool chooseNet(const wifisync::Seen& s) {
  const std::vector<wifistore::Net> known = wifistore::load();
  const wifistore::Net* k = wifistore::find(known, s.ssid);
  std::string pass;
  if (k) {
    wifisync::Report r = sendVia(k->ssid, k->pass);
    if (r.what != wifisync::Outcome::ConnectFailed) {
      showReport(r);
      return true;
    }
    show({"기억한 비밀번호로 붙지 못했습니다.", "", "비밀번호를 다시 치십시오."}, true);
    vTaskDelay(pdMS_TO_TICKS(1500));
  } else if (s.open) {
    showReport(sendVia(s.ssid, ""));
    return true;
  }
  if (!askPassword(s.ssid, pass)) return false;
  showReport(sendVia(s.ssid, pass));
  return true;
}

void run() {
  drain();
  // 메뉴가 열린 동안 큰 고리(자동 저장)가 돌지 않는다. 열기 직전에 친 글을 먼저 저장한다
  if (s_save) s_save();
  if (!wifisync::hasKey()) {
    showResult({"이 기기에는 열쇠가 없어 메모 앱으로 보낼 수 없습니다.",
                "맥에서 열쇠를 만들고 다시 구워야 합니다."});
    return;
  }
  std::vector<wifisync::Seen> seen = scanNow(true);
  int cursor = 0;
  for (;;) {
    std::vector<Item> items;
    const wifisync::Seen* bestKnown = nullptr;
    for (const wifisync::Seen& s : seen) {
      if (s.known) {
        bestKnown = &s;  // 센 것부터 놓여 있다
        break;
      }
    }
    if (bestKnown) items.push_back({Item::SendNow, -1});
    for (int i = 0; i < (int)seen.size() && i < MAX_LISTED; ++i) items.push_back({Item::Net, i});
    items.push_back({Item::Rescan, -1});
    if (cursor >= (int)items.size()) cursor = (int)items.size() - 1;
    if (cursor < 0) cursor = 0;

    const int pending = wifisync::pendingCount();
    std::vector<std::string> lines;
    lines.push_back("Wi-Fi · 안 보낸 메모 " + std::to_string(pending) + "개");
    for (int i = 0; i < (int)items.size(); ++i) {
      std::string l = i == cursor ? "▶ " : "    ";
      const Item& it = items[(size_t)i];
      if (it.kind == Item::SendNow) {
        l += "지금 보내기(" + shortName(bestKnown->ssid, SSID_SHOWN) + ")";
      } else if (it.kind == Item::Rescan) {
        l += "다시 찾기";
      } else {
        const wifisync::Seen& s = seen[(size_t)it.seen];
        l += shortName(s.ssid, SSID_SHOWN);
        if (s.known) l += " · 기억함";
        if (s.open) l += " · 열림";
        l += " · ";
        l += signalOf(s.rssi);
      }
      lines.push_back(l);
    }
    lines.push_back(seen.empty() ? "잡히는 Wi-Fi 가 없습니다. 아이폰 핫스팟은 호환성 최대화를 켭니다."
                                 : "위아래로 고르고 Enter. Esc 는 나가기.");
    show(lines, true);

    memolink::Packet p;
    if (!waitKey(IDLE_CLOSE_MS, p)) return;  // 1분 동안 키가 없으면 닫는다
    bool chosen = false;
    do {
      const C c = cmdOf(p);
      if (c == C::Escape) return;
      if (c == C::Up) cursor = (cursor + (int)items.size() - 1) % (int)items.size();
      if (c == C::Down || c == C::Tab) cursor = (cursor + 1) % (int)items.size();
      if (c == C::Enter) {
        chosen = true;
        break;
      }
    } while (waitKey(0, p));
    if (!chosen) continue;

    const Item it = items[(size_t)cursor];
    if (it.kind == Item::Rescan) {
      seen = scanNow(false);
      cursor = 0;
      continue;
    }
    const wifisync::Seen target = it.kind == Item::SendNow ? *bestKnown : seen[(size_t)it.seen];
    if (chooseNet(target)) return;
    // 비밀번호에서 뒤로 왔다: 목록으로
  }
}

}  // namespace

void begin(SaveFn save) {
  s_save = save;
  s_keys = xQueueCreate(QUEUE_LEN, sizeof(memolink::Packet));
}

bool active() { return s_active; }

void requestOpen() {
  if (!s_keys) return;
  s_active = true;  // 이 뒤로 온 편집은 메뉴로 간다
  s_open = true;
}

void feed(const memolink::Packet& p) {
  if (s_keys) xQueueSend(s_keys, &p, 0);  // 가득 차면 버린다(메뉴 키라 잃어도 된다)
}

void poll() {
  if (!s_open) return;
  s_open = false;
  ESP_LOGI(TAG, "열기");
  run();
  drain();
  s_active = false;
  screen::resume();
  ESP_LOGI(TAG, "닫기");
}

}  // namespace wifimenu
