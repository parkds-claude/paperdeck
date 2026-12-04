#include "wifi_sync.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <set>
#include <strings.h>
#include <sys/time.h>

#include "clock_text.h"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include "mbedtls/md.h"
#include "memo_name.h"
#include "sdkconfig.h"
#include "storage.h"
#include "sync_plan.h"
#include "wifi_store.h"

#if __has_include("NotesSecret.h")
#include "NotesSecret.h"
#define HAVE_NOTES_KEY 1
#else
#define HAVE_NOTES_KEY 0  // 열쇠가 없으면 보내지 않는다(notes-bridge/tools/make_key.sh 가 만든다)
#endif

namespace wifisync {

namespace {

const char* TAG = "wifisync";
const char* SENT_PATH = "/memo/.sent";
const char* SENT_TMP = "/memo/.sent.tmp";
const uint32_t CONNECT_MS = 15000;
const uint32_t HTTP_TIMEOUT_MS = 20000;
const uint32_t BUDGET_MS = 20000;  // 한 번 붙어서 보내는 시간. 넘으면 끊고 큰 고리(단추 · 키)를 한 바퀴 돌린다
const int AUTO_TRIES = 2;          // 저절로 보낼 때 해 보는 아는 Wi-Fi 수
const EventBits_t GOT_IP = BIT0;
const EventBits_t DISCONNECTED = BIT1;

SemaphoreHandle_t s_mu = nullptr;  // s_sent · s_pending
std::vector<syncplan::Sent> s_sent;
std::set<int> s_pending;
volatile uint32_t s_lastFail = 0;
volatile bool s_connected = false;    // IP 를 받았고 아직 끊기지 않았다
volatile bool s_channelBad = false;   // ESP-NOW 채널로 돌아가지 못했다
EventGroupHandle_t s_ev = nullptr;
size_t s_fileLimit = 0;  // 파일을 읽을 바이트 한도(0 = 끝까지). 넘는 파일은 보내지 않는다(begin)

// 보낼 메모를 읽는다. 한도를 넘는 파일은 잘린 글을 보내면 메모 앱의 메모가 잘리므로 false.
bool loadForSend(int n, std::string& text) {
  bool cut = false;
  if (!store::load(n, text, s_fileLimit, &cut)) return false;
  if (cut) {
    ESP_LOGW(TAG, "메모 %d 가 %u 바이트를 넘어 보내지 않는다", n, (unsigned)s_fileLimit);
    return false;
  }
  return true;
}

struct Lock {
  Lock() { xSemaphoreTake(s_mu, portMAX_DELAY); }
  ~Lock() { xSemaphoreGive(s_mu); }
};

uint32_t nowMs() { return (uint32_t)(esp_timer_get_time() / 1000); }

void noteFailure() {
  const uint32_t t = nowMs();
  s_lastFail = t == 0 ? 1 : t;  // 0 은 "실패 없음"
}

void onEvent(void*, esp_event_base_t base, int32_t id, void*) {
  if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
    s_connected = false;
    xEventGroupSetBits(s_ev, DISCONNECTED);
  }
  if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
    s_connected = true;
    xEventGroupSetBits(s_ev, GOT_IP);
  }
}

void loadSent() {
  std::string text;
  FILE* f = std::fopen(SENT_PATH, "rb");
  if (f) {
    char buf[256];
    size_t got;
    while ((got = std::fread(buf, 1, sizeof(buf), f)) > 0) text.append(buf, got);
    std::fclose(f);
  }
  s_sent = syncplan::parseSent(text);
}

// s_mu 를 쥔 채 부른다. 임시 파일에 쓴 뒤 이름을 바꾼다.
void saveSentLocked() {
  const std::string text = syncplan::formatSent(s_sent);
  FILE* f = std::fopen(SENT_TMP, "wb");
  if (!f) return;
  bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
  if (std::fclose(f) != 0) ok = false;
  if (!ok || std::rename(SENT_TMP, SENT_PATH) != 0) {
    std::remove(SENT_TMP);
    ESP_LOGW(TAG, "보낸 기록을 적지 못했다(다음에 다시 보낼 뿐이다)");
  }
}

// 키보드 받기 채널로 돌아간다. 끊긴 직후에는 거절될 수 있어 몇 번 해 본다.
bool backToEspNow() {
  for (int i = 0; i < 10; ++i) {
    if (esp_wifi_set_channel(CONFIG_MEMO_ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE) == ESP_OK) {
      s_channelBad = false;
      return true;
    }
    vTaskDelay(pdMS_TO_TICKS(100));
  }
  s_channelBad = true;  // 큰 고리의 ensureChannel 이 다시 해 본다
  ESP_LOGE(TAG, "채널 %d 로 돌아가지 못했다", CONFIG_MEMO_ESPNOW_CHANNEL);
  return false;
}

bool connectOnce(const std::string& ssid, const std::string& pass) {
  wifi_config_t c;
  std::memset(&c, 0, sizeof(c));
  std::memcpy(c.sta.ssid, ssid.data(), std::min(ssid.size(), sizeof(c.sta.ssid)));
  std::memcpy(c.sta.password, pass.data(), std::min(pass.size(), sizeof(c.sta.password) - 1));
  // 비밀번호가 있으면 같은 이름의 열린 Wi-Fi 에 붙지 않는다(8자 미만은 옛 WEP 로 본다)
  c.sta.threshold.authmode = pass.empty() ? WIFI_AUTH_OPEN : pass.size() < 8 ? WIFI_AUTH_WEP : WIFI_AUTH_WPA_PSK;
  c.sta.pmf_cfg.capable = true;
  c.sta.pmf_cfg.required = false;
  c.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
  c.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
  if (esp_wifi_set_config(WIFI_IF_STA, &c) != ESP_OK) return false;
  xEventGroupClearBits(s_ev, GOT_IP | DISCONNECTED);
  if (esp_wifi_connect() != ESP_OK) return false;
  xEventGroupWaitBits(s_ev, GOT_IP | DISCONNECTED, pdFALSE, pdFALSE, pdMS_TO_TICKS(CONNECT_MS));
  return s_connected;  // IP 를 받은 뒤 바로 끊겼으면 붙지 못한 것으로 본다
}

bool s_quick = false;  // sendAuto(quick) 동안: 붙기를 한 번만 해 본다

bool connect(const std::string& ssid, const std::string& pass) {
  for (int i = 0; i < (s_quick ? 1 : 2); ++i) {  // 붙자마자 한 번 끊기는 공유기가 있다. 한 번 더 해 본다
    if (connectOnce(ssid, pass)) return true;
    esp_wifi_disconnect();
    vTaskDelay(pdMS_TO_TICKS(300));
  }
  return false;
}

void disconnect() {
  if (s_connected) {
    xEventGroupClearBits(s_ev, DISCONNECTED);
    if (esp_wifi_disconnect() == ESP_OK) {
      xEventGroupWaitBits(s_ev, DISCONNECTED, pdFALSE, pdFALSE, pdMS_TO_TICKS(3000));
    }
  } else {
    esp_wifi_disconnect();  // 붙는 중이었으면 멈춘다
  }
  backToEspNow();
}

// 메모 앱 서버의 답 머리말(Date)로 기기 시계를 맞춘다. 이 연결은 TLS 로 우리 서버에만 간다.
// 기기에는 시계 값이 없다(2026-12-03). 맞춘 시각은 큰 고리가 시계 칩에 적는다(takeClockSet).
volatile bool s_clockSet = false;

void setClockFrom(const char* httpDate) {
  int64_t utc = 0;
  if (!clocktext::parseHttpDate(httpDate, &utc) || !clocktext::valid(utc)) return;
  struct timeval now;
  gettimeofday(&now, nullptr);
  const int64_t diff = (int64_t)now.tv_sec - utc;
  if (diff > -2 && diff < 2) return;  // 이미 맞다
  struct timeval tv;
  tv.tv_sec = (time_t)utc;
  tv.tv_usec = 0;
  if (settimeofday(&tv, nullptr) != 0) {
    ESP_LOGW(TAG, "시계를 맞추지 못했다");
    return;
  }
  s_clockSet = true;
  ESP_LOGI(TAG, "시계를 맞췄다: %s %s", clocktext::dateOf(utc).c_str(), clocktext::hhmm(utc).c_str());
}

esp_err_t onHttp(esp_http_client_event_t* e) {
  if (e->event_id == HTTP_EVENT_ON_HEADER && e->header_key && e->header_value &&
      strcasecmp(e->header_key, "Date") == 0) {
    setClockFrom(e->header_value);
  }
  if (e->event_id == HTTP_EVENT_ON_DATA && e->user_data && e->data_len > 0) {
    std::string* out = static_cast<std::string*>(e->user_data);
    if (out->size() < 2048) out->append(static_cast<const char*>(e->data), (size_t)e->data_len);
  }
  return ESP_OK;
}

// 한 번 붙은 동안 쓰는 HTTP 연결 하나. 같은 연결로 여러 요청을 보내 TLS 를 한 번만 맺는다
// (서버가 끊으면 esp_http_client 가 다시 맺는다).
class Http {
 public:
  explicit Http(const std::string& base) : base_(base) {
    esp_http_client_config_t cfg;
    std::memset(&cfg, 0, sizeof(cfg));
    url_ = base_ + "challenge";
    cfg.url = url_.c_str();
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.timeout_ms = HTTP_TIMEOUT_MS;
    cfg.event_handler = onHttp;
    cfg.user_data = &reply_;
    cfg.user_agent = "PaperDeck-Memo/1";
    cfg.disable_auto_redirect = true;
    c_ = esp_http_client_init(&cfg);
  }
  ~Http() {
    if (c_) esp_http_client_cleanup(c_);
  }
  Http(const Http&) = delete;
  Http& operator=(const Http&) = delete;

  // 상태 코드를 돌려준다. 닿지 못했으면 -1. 답 본문은 reply().
  int get(const char* path) { return perform(path, nullptr, "", ""); }
  int post(const char* path, const std::string& body, const std::string& nonce, const std::string& sig) {
    return perform(path, &body, nonce, sig);
  }
  const std::string& reply() const { return reply_; }

 private:
  int perform(const char* path, const std::string* body, const std::string& nonce, const std::string& sig) {
    if (!c_) return -1;
    reply_.clear();
    url_ = base_ + path;
    esp_http_client_set_url(c_, url_.c_str());
    if (body) {
      esp_http_client_set_method(c_, HTTP_METHOD_POST);
      esp_http_client_set_header(c_, "Content-Type", "application/json; charset=utf-8");
      esp_http_client_set_header(c_, "X-Memo-Nonce", nonce.c_str());
      esp_http_client_set_header(c_, "X-Memo-Sig", sig.c_str());
      esp_http_client_set_post_field(c_, body->data(), (int)body->size());
    } else {
      esp_http_client_set_method(c_, HTTP_METHOD_GET);
      esp_http_client_delete_header(c_, "Content-Type");
      esp_http_client_delete_header(c_, "X-Memo-Nonce");
      esp_http_client_delete_header(c_, "X-Memo-Sig");
      esp_http_client_set_post_field(c_, nullptr, 0);
    }
    esp_err_t err = esp_http_client_perform(c_);
    if (err != ESP_OK) {
      ESP_LOGW(TAG, "HTTP 실패: %s", esp_err_to_name(err));
      esp_http_client_close(c_);  // 다음 요청은 새로 맺는다
      return -1;
    }
    return esp_http_client_get_status_code(c_);
  }

  std::string base_;
  std::string url_;
  std::string reply_;
  esp_http_client_handle_t c_ = nullptr;
};

// HMAC-SHA256(열쇠, nonce + "\n" + 본문)의 16진. 열쇠가 없으면 "".
std::string sign(const std::string& nonce, const std::string& body) {
#if !HAVE_NOTES_KEY
  (void)nonce;
  (void)body;
  return std::string();
#else
  uint8_t out[32];
  mbedtls_md_context_t ctx;
  mbedtls_md_init(&ctx);
  bool ok = mbedtls_md_setup(&ctx, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 1) == 0 &&
            mbedtls_md_hmac_starts(&ctx, notessecret::KEY, sizeof(notessecret::KEY)) == 0 &&
            mbedtls_md_hmac_update(&ctx, (const unsigned char*)nonce.data(), nonce.size()) == 0 &&
            mbedtls_md_hmac_update(&ctx, (const unsigned char*)"\n", 1) == 0 &&
            mbedtls_md_hmac_update(&ctx, (const unsigned char*)body.data(), body.size()) == 0 &&
            mbedtls_md_hmac_finish(&ctx, out) == 0;
  mbedtls_md_free(&ctx);
  return ok ? syncplan::toHex(out, sizeof(out)) : std::string();
#endif
}

// {"nonce": "…32자 16진…"} 에서 값을 꺼낸다.
std::string parseNonce(const std::string& body) {
  size_t k = body.find("\"nonce\"");
  if (k == std::string::npos) return std::string();
  size_t colon = body.find(':', k);
  if (colon == std::string::npos) return std::string();
  size_t q = body.find('"', colon);
  if (q == std::string::npos || q + 33 >= body.size()) return std::string();
  std::string n = body.substr(q + 1, 32);
  for (char c : n) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return std::string();
  }
  return body[q + 33] == '"' ? n : std::string();
}

Outcome classify(int status) {
  if (status < 0) return Outcome::NoInternet;
  if (status == 401) return Outcome::Refused;
  if (status == 503) return Outcome::NotesFailed;
  return Outcome::ServerDown;  // 409(두 번) · 502 · 530(터널) · 404(길 없음) 등
}

bool isFailure(Outcome o) { return o != Outcome::Sent && o != Outcome::NothingToSend; }

enum class One : uint8_t { Ok, Skip, Stop };

// 메모 하나를 보낸다. Skip = 이 메모만 못 보냄(다음 메모로), Stop = 더 보내지 않음(why 에 까닭).
One sendOne(Http& http, int n, const std::string& text, Outcome& why) {
  std::string name = store::nameOf(n);
  if (name.empty()) name = memoname::fileNameOf(n, "");
  const std::string body = syncplan::memoJson(n, memoname::labelOf(name), text);
  for (int attempt = 0; attempt < 2; ++attempt) {  // 409(nonce 지남)면 새 nonce 로 한 번 더
    int st = http.get("challenge");
    const std::string nonce = st == 200 ? parseNonce(http.reply()) : std::string();
    if (nonce.empty()) {
      why = st == 200 ? Outcome::ServerDown : classify(st);
      return One::Stop;
    }
    const std::string sig = sign(nonce, body);
    if (sig.empty()) {
      why = Outcome::NoKey;  // 서명을 만들지 못했다(mbedTLS 오류)
      return One::Stop;
    }
    st = http.post("memo", body, nonce, sig);
    if (st == 200) return One::Ok;
    ESP_LOGW(TAG, "메모 %d 보내기 실패: HTTP %d", n, st);
    if (st == 409) continue;
    if (st == 400 || st == 413) {
      why = Outcome::Rejected;  // 이 메모만의 문제다. 나머지는 보낸다
      return One::Skip;
    }
    why = classify(st);
    return One::Stop;
  }
  why = Outcome::ServerDown;
  return One::Stop;
}

}  // namespace

bool takeClockSet() {
  const bool was = s_clockSet;
  s_clockSet = false;
  return was;
}

void begin(size_t maxFileBytes) {
  s_fileLimit = maxFileBytes;
  s_mu = xSemaphoreCreateMutex();
  s_ev = xEventGroupCreate();
  esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, onEvent, nullptr);
  esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, onEvent, nullptr);
  Lock l;
  loadSent();
  for (int n : store::list()) {
    std::string text;
    if (loadForSend(n, text) && syncplan::worthSending(text) && syncplan::needsSend(s_sent, n, text)) {
      s_pending.insert(n);
    }
  }
  ESP_LOGI(TAG, "메모 앱 보내기: 열쇠 %s, 안 보낸 메모 %d, 아는 Wi-Fi %d", HAVE_NOTES_KEY ? "있음" : "없음",
           (int)s_pending.size(), (int)wifistore::load().size());
}

bool hasKey() { return HAVE_NOTES_KEY != 0; }

void noteSaved(int n, const std::string& text) {
  if (!s_mu) return;
  Lock l;
  if (syncplan::worthSending(text) && syncplan::needsSend(s_sent, n, text)) {
    s_pending.insert(n);
  } else {
    s_pending.erase(n);
  }
}

int pendingCount() {
  if (!s_mu) return 0;
  Lock l;
  return (int)s_pending.size();
}

uint32_t lastFailMs() { return s_lastFail; }

void markFailure() { noteFailure(); }

bool ensureChannel() {
  uint8_t primary = 0;
  wifi_second_chan_t second = WIFI_SECOND_CHAN_NONE;
  if (esp_wifi_get_channel(&primary, &second) == ESP_OK && primary == CONFIG_MEMO_ESPNOW_CHANNEL) {
    s_channelBad = false;
    return true;
  }
  ESP_LOGW(TAG, "채널이 %d 이다. %d 로 되돌린다", (int)primary, CONFIG_MEMO_ESPNOW_CHANNEL);
  esp_wifi_disconnect();
  return backToEspNow();
}

std::vector<Seen> scan() {
  std::vector<Seen> out;
  wifi_scan_config_t sc;
  std::memset(&sc, 0, sizeof(sc));
  sc.show_hidden = false;
  sc.scan_type = WIFI_SCAN_TYPE_ACTIVE;
  if (esp_wifi_scan_start(&sc, true) == ESP_OK) {
    uint16_t num = 24;
    std::vector<wifi_ap_record_t> recs(num);
    if (esp_wifi_scan_get_ap_records(&num, recs.data()) == ESP_OK) {
      const std::vector<wifistore::Net> known = wifistore::load();
      for (uint16_t i = 0; i < num; ++i) {
        const std::string ssid((const char*)recs[i].ssid, strnlen((const char*)recs[i].ssid, sizeof(recs[i].ssid)));
        if (ssid.empty()) continue;
        auto it = std::find_if(out.begin(), out.end(), [&](const Seen& s) { return s.ssid == ssid; });
        if (it != out.end()) {
          it->rssi = std::max(it->rssi, (int)recs[i].rssi);
          continue;
        }
        Seen s;
        s.ssid = ssid;
        s.rssi = recs[i].rssi;
        s.open = recs[i].authmode == WIFI_AUTH_OPEN;
        s.known = wifistore::find(known, ssid) != nullptr;
        out.push_back(s);
      }
    }
  } else {
    esp_wifi_clear_ap_list();
  }
  backToEspNow();
  std::sort(out.begin(), out.end(), [](const Seen& a, const Seen& b) { return a.rssi > b.rssi; });
  return out;
}

Report send(const std::string& ssid, const std::string& pass) {
  Report r;
  r.what = Outcome::NothingToSend;
  r.sent = 0;
  r.left = pendingCount();
  r.more = false;
  if (!hasKey()) {
    r.what = Outcome::NoKey;
    return r;
  }
  if (!connect(ssid, pass)) {
    disconnect();
    r.what = Outcome::ConnectFailed;
  } else {
    std::vector<int> todo;
    {
      Lock l;
      todo.assign(s_pending.begin(), s_pending.end());
    }
    bool rejected = false;
    {
      Http http(CONFIG_MEMO_NOTES_URL);
      const uint32_t start = nowMs();
      // 시계를 아직 못 맞췄으면 보낼 메모가 없어도 한 번 물어 답 머리말의 시각을 받는다
      if (!clocktext::valid((int64_t)time(nullptr))) http.get("challenge");
      for (int n : todo) {
        if (nowMs() - start >= BUDGET_MS) {
          r.more = true;  // 남은 것은 큰 고리를 한 바퀴 돈 뒤 이어서
          break;
        }
        std::string text;
        if (!loadForSend(n, text)) continue;  // 못 읽은 메모 · 한도를 넘는 메모는 남겨 둔다(10분 뒤 다시)
        {
          Lock l;
          if (!syncplan::worthSending(text) || !syncplan::needsSend(s_sent, n, text)) {
            s_pending.erase(n);
            continue;
          }
        }
        Outcome why = Outcome::Sent;
        const One got = sendOne(http, n, text, why);
        if (got == One::Stop) {
          r.what = why;
          break;
        }
        if (got == One::Skip) {
          rejected = true;
          continue;
        }
        Lock l;
        syncplan::markSent(s_sent, n, text);
        s_pending.erase(n);
        saveSentLocked();
        ++r.sent;
      }
    }  // 연결을 닫은 뒤 끊는다
    disconnect();
    if (!isFailure(r.what)) {
      r.what = rejected ? Outcome::Rejected : r.sent > 0 ? Outcome::Sent : Outcome::NothingToSend;
    }
  }
  r.left = pendingCount();
  // 실패했거나, 시간이 남았는데도 못 보낸 것이 있으면(못 읽음 · 거절) 10분 뒤에 다시 한다.
  // 그러지 않으면 큰 고리가 곧 다시 부른다. 거절(메모 하나만의 문제)은 이어 보내기를 막지 않는다.
  const bool failed = isFailure(r.what) && r.what != Outcome::Rejected;
  if (failed || (r.left > 0 && !r.more)) {
    noteFailure();
  } else {
    s_lastFail = 0;
  }
  ESP_LOGI(TAG, "보내기 끝: 결과 %d, 보냄 %d, 남음 %d%s", (int)r.what, r.sent, r.left, r.more ? ", 이어서" : "");
  return r;
}

Report sendAutoOnce(int maxTries);

Report sendAuto(bool quick) {
  s_quick = quick;
  Report r = sendAutoOnce(quick ? 1 : AUTO_TRIES);
  s_quick = false;
  return r;
}

Report sendAutoOnce(int maxTries) {
  Report r;
  r.sent = 0;
  r.left = pendingCount();
  r.more = false;
  r.what = Outcome::NoKnownNetwork;
  if (!hasKey()) {
    r.what = Outcome::NoKey;
    return r;
  }
  const std::vector<wifistore::Net> known = wifistore::load();
  int tries = 0;
  if (!known.empty()) {
    for (const Seen& s : scan()) {
      const wifistore::Net* k = wifistore::find(known, s.ssid);
      if (!k) continue;
      r = send(k->ssid, k->pass);
      // 붙지 못했거나 인터넷이 안 되면 다음으로 센 아는 Wi-Fi 를 해 본다
      if ((r.what != Outcome::ConnectFailed && r.what != Outcome::NoInternet) || ++tries >= maxTries) return r;
    }
  }
  if (r.what == Outcome::NoKnownNetwork) noteFailure();
  return r;
}

const char* describe(const Report& r, char* buf, size_t cap) {
  const char* what = "";
  switch (r.what) {
    case Outcome::Sent: what = "메모 앱으로 보냈습니다."; break;
    case Outcome::NothingToSend: what = "보낼 메모가 없습니다(모두 보냄)."; break;
    case Outcome::NoKey: what = "열쇠가 없어 보낼 수 없습니다."; break;
    case Outcome::NoKnownNetwork: what = "아는 Wi-Fi 가 잡히지 않습니다."; break;
    case Outcome::ConnectFailed: what = "Wi-Fi 에 붙지 못했습니다(비밀번호 · 2.4 GHz)."; break;
    case Outcome::NoInternet: what = "인터넷이 되지 않습니다."; break;
    case Outcome::Refused: what = "맥가 거절했습니다(열쇠가 다름)."; break;
    case Outcome::ServerDown: what = "맥에 닿지 못했습니다."; break;
    case Outcome::NotesFailed: what = "맥 메모 앱이 실패했습니다."; break;
    case Outcome::Rejected: what = "맥가 받지 않은 메모가 있습니다."; break;
  }
  if (r.what == Outcome::Sent) {
    std::snprintf(buf, cap, "메모 %d개를 메모 앱으로 보냈습니다.", r.sent);
  } else if (r.sent > 0) {
    std::snprintf(buf, cap, "%d개 보냄. %s", r.sent, what);
  } else {
    std::snprintf(buf, cap, "%s", what);
  }
  return buf;
}

const char* statusText(char* buf, size_t cap) {
  const int n = pendingCount();
  if (cap == 0) return buf;
  if (s_channelBad) {
    std::snprintf(buf, cap, "수신 채널 이상");
  } else if (n > 0 && hasKey()) {
    std::snprintf(buf, cap, "앱 %d 남음", n);
  } else {
    buf[0] = '\0';
  }
  return buf;
}

}  // namespace wifisync
