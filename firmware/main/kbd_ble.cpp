#include "kbd_ble.h"

#include <cstdlib>
#include <cstring>

#include "esp_log.h"
#include "esp_random.h"
#include "freertos/task.h"
#include "hidmap.h"
#include "nvs.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
// Stick(coreink-keyboard) 의 순수 모듈을 함께 쓴다. 그 폴더에도 board.h 가 있어 포함 경로에 넣지 않고 길로 부른다.
#include "../../shared/ble_adv.h"
#include "../../shared/kb_report.h"

extern "C" void ble_store_config_init(void);

namespace kbd {

namespace {

const char* TAG = "kbd";

// ── 값 ──
const int8_t MIN_RSSI = -85;             // 이보다 약한 키보드는 고르지 않는다(이웃 키보드를 잡지 않게)
const uint32_t PICK_MS = 1500;           // 첫 후보를 본 뒤 더 센 것을 기다리는 시간
const int32_t PAIR_CONNECT_MS = 10000;   // 짝짓기 때 붙기를 기다리는 시간
const uint32_t RETRY_MS = 1000;          // 다시 붙기를 다시 해 보기까지
const size_t MAP_MAX = 2048;             // 보고서 지도 한도(찾는 동안만 잡는다). 넘는 뒤쪽은 버린다
const int MAX_CHR = 16;                  // HID 서비스의 Report · Report Map 특성 한도
const int MAX_KBD = hidmap::MAX_IDS;     // 받는 키보드 보고서 한도
const uint16_t UUID_HID = 0x1812, UUID_REPORT_MAP = 0x2A4B, UUID_REPORT = 0x2A4D;
const uint16_t UUID_REPORT_REF = 0x2908, UUID_CCCD = 0x2902;
const int ERR_PINKEY_MISSING = BLE_HS_ERR_HCI_BASE + 0x06;  // 키보드가 짝 기억을 잃었다

// ── 다른 작업과 나누는 것(s_mux 로 지킨다) ──
portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
Info s_info;

// ── 아래는 NimBLE 호스트 작업에서만 만진다 ──
QueueHandle_t s_q = nullptr;
uint8_t s_own = BLE_OWN_ADDR_PUBLIC;
bool s_synced = false;
bool s_pairing = false;
uint16_t s_conn = BLE_HS_CONN_HANDLE_NONE;
bool s_encrypted = false;
State s_state = State::Off;  // s_info.state 의 호스트 작업 쪽 사본(잠금 없이 읽는다)

struct Candidate {
  bool have;
  ble_addr_t addr;
  int8_t rssi;
  char name[32];
  uint32_t firstAt;
};
Candidate s_cand;

struct Chr {
  uint16_t def, val, uuid, ref, cccd;
  uint8_t props, id, type;
};
Chr s_chr[MAX_CHR];
int s_nchr = 0;
uint16_t s_svcStart = 0, s_svcEnd = 0;
uint8_t* s_map = nullptr;
size_t s_mapLen = 0;
int s_step = 0;  // 보고서 참조 읽기 · CCCD 쓰기의 차례
// 연결이 끊기면 NimBLE 은 걸린 GATT 일의 부름(ENOTCONN)을 DISCONNECT 사건보다 먼저 부른다.
// 그때 다음 차례로 넘어가 "준비됨"이 되지 않게 이 깃발로 찾기 사슬을 멈춘다. CONNECT 때 내린다.
bool s_broken = false;

// 키를 받는 보고서 손잡이. 같은 키보드가 다시 붙으면 GATT 찾기가 끝나기 전에도 받는다(첫 키를 잃지 않게).
uint16_t s_kbd[MAX_KBD];
int s_nkbd = 0;
ble_addr_t s_kbdPeer;
bool s_kbdKnown = false;
bool s_accept = false;  // 지금 연결에서 s_kbd 의 알림을 받는다

// 키 보고서 손잡이를 NVS 에 둔다. 켠 뒤 처음 다시 붙을 때도 GATT 찾기를 기다리지 않고 첫 키를 받는다.
struct Saved {
  uint8_t type;
  uint8_t val[6];
  uint8_t n;
  uint16_t h[MAX_KBD];
};

void loadHandles() {
  nvs_handle_t nh;
  if (nvs_open("kbd", NVS_READONLY, &nh) != ESP_OK) return;
  Saved sv;
  size_t len = sizeof(sv);
  if (nvs_get_blob(nh, "rep", &sv, &len) == ESP_OK && len == sizeof(sv) && sv.n > 0 && sv.n <= MAX_KBD) {
    s_kbdPeer.type = sv.type;
    memcpy(s_kbdPeer.val, sv.val, 6);
    s_nkbd = sv.n;
    memcpy(s_kbd, sv.h, sizeof(s_kbd));
    s_kbdKnown = true;
    ESP_LOGI(TAG, "기억한 키보드 보고서 %d개", s_nkbd);
  }
  nvs_close(nh);
}

void saveHandles() {
  Saved sv;
  memset(&sv, 0, sizeof(sv));
  sv.type = s_kbdPeer.type;
  memcpy(sv.val, s_kbdPeer.val, 6);
  sv.n = (uint8_t)s_nkbd;
  memcpy(sv.h, s_kbd, sizeof(sv.h));
  nvs_handle_t nh;
  if (nvs_open("kbd", NVS_READWRITE, &nh) != ESP_OK) return;
  Saved old;
  size_t len = sizeof(old);
  // 같으면 쓰지 않는다(다시 붙을 때마다 플래시를 쓰지 않게)
  if (!(nvs_get_blob(nh, "rep", &old, &len) == ESP_OK && len == sizeof(old) && memcmp(&old, &sv, sizeof(sv)) == 0)) {
    if (nvs_set_blob(nh, "rep", &sv, sizeof(sv)) == ESP_OK) nvs_commit(nh);
  }
  nvs_close(nh);
}

ble_npl_event s_evPair, s_evStop;
ble_npl_callout s_pick, s_retry;

uint32_t nowMs() { return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS); }

void setState(State s) {
  s_state = s;
  taskENTER_CRITICAL(&s_mux);
  s_info.state = s;
  s_info.pairing = s_pairing;
  taskEXIT_CRITICAL(&s_mux);
}

void setPasskey(uint32_t k) {
  s_state = State::Passkey;
  taskENTER_CRITICAL(&s_mux);
  s_info.passkey = k;
  s_info.state = State::Passkey;
  taskEXIT_CRITICAL(&s_mux);
}

void setName(const char* n) {
  taskENTER_CRITICAL(&s_mux);
  snprintf(s_info.name, sizeof(s_info.name), "%s", n ? n : "");
  taskEXIT_CRITICAL(&s_mux);
}

void push(ItemKind k, uint8_t mod = 0, const uint8_t* keys = nullptr) {
  if (!s_q) return;
  Item it;
  memset(&it, 0, sizeof(it));
  it.kind = k;
  it.mod = mod;
  if (keys) memcpy(it.keys, keys, 6);
  if (xQueueSend(s_q, &it, 0) != pdTRUE) ESP_LOGW(TAG, "키 줄이 가득 차 하나를 버렸다");
}

bool bondedPeer(ble_addr_t* out) {
  ble_addr_t peers[MYNEWT_VAL(BLE_STORE_MAX_BONDS)];
  int n = 0;
  if (ble_store_util_bonded_peers(peers, &n, MYNEWT_VAL(BLE_STORE_MAX_BONDS)) != 0 || n == 0) return false;
  *out = peers[n - 1];  // 가장 나중에 맺은 것
  return true;
}

void freeMap() {
  free(s_map);
  s_map = nullptr;
  s_mapLen = 0;
}

int gapEvent(struct ble_gap_event* e, void* arg);
void startScan();

// 짝 기억이 있으면 키보드가 깨기를 기다린다(낮은 비율로 계속 듣는다). 없으면 쉰다.
void waitForBonded() {
  if (!s_synced || s_pairing || s_conn != BLE_HS_CONN_HANDLE_NONE) return;
  if (ble_gap_conn_active() || ble_gap_disc_active()) return;
  ble_addr_t peer;
  if (!bondedPeer(&peer)) {
    setState(State::Idle);
    return;
  }
  ble_gap_conn_params cp;
  memset(&cp, 0, sizeof(cp));
  cp.scan_itvl = 0x140;  // 200ms 마다 30ms 듣는다(전지 · Wi-Fi 와 나눠 쓰기)
  cp.scan_window = 0x30;
  cp.itvl_min = 12;  // 15ms
  cp.itvl_max = 24;  // 30ms
  cp.latency = 0;
  cp.supervision_timeout = 500;  // 5초
  const int rc = ble_gap_connect(s_own, &peer, BLE_HS_FOREVER, &cp, gapEvent, nullptr);
  if (rc != 0) {
    ESP_LOGW(TAG, "다시 붙기 시작 실패 %d", rc);
    ble_npl_callout_reset(&s_retry, ble_npl_time_ms_to_ticks32(RETRY_MS));
    return;
  }
  setState(State::Waiting);
}

// ── 짝짓기 찾기 ──

void connectCandidate() {
  if (!s_pairing || !s_cand.have) return;
  ble_gap_disc_cancel();
  ble_gap_conn_params cp;
  memset(&cp, 0, sizeof(cp));
  cp.scan_itvl = 0x50;
  cp.scan_window = 0x30;
  cp.itvl_min = 12;
  cp.itvl_max = 24;
  cp.supervision_timeout = 500;
  setName(s_cand.name);
  ESP_LOGI(TAG, "키보드 고름: %s, RSSI %d", s_cand.name[0] ? s_cand.name : "(이름 없음)", s_cand.rssi);
  const int rc = ble_gap_connect(s_own, &s_cand.addr, PAIR_CONNECT_MS, &cp, gapEvent, nullptr);
  s_cand.have = false;
  if (rc != 0) {
    ESP_LOGW(TAG, "붙기 시작 실패 %d", rc);
    startScan();
    return;
  }
  setState(State::Connecting);
}

void onPick(ble_npl_event*) { connectCandidate(); }

void onDisc(const ble_gap_disc_desc& d) {
  if (!s_pairing) return;
  const bleadv::Info in = bleadv::parse(d.data, d.length_data);
  if (d.event_type == BLE_HCI_ADV_RPT_EVTYPE_SCAN_RSP) {
    // 찾기 응답에만 이름이 있는 키보드가 있다
    if (s_cand.have && ble_addr_cmp(&d.addr, &s_cand.addr) == 0 && in.name[0] && !s_cand.name[0])
      snprintf(s_cand.name, sizeof(s_cand.name), "%s", in.name);
    return;
  }
  if (!bleadv::isPairingKeyboard(in) || d.rssi < MIN_RSSI) return;
  if (!s_cand.have) {
    s_cand.have = true;
    s_cand.addr = d.addr;
    s_cand.rssi = d.rssi;
    snprintf(s_cand.name, sizeof(s_cand.name), "%s", in.name);
    s_cand.firstAt = nowMs();
    ble_npl_callout_reset(&s_pick, ble_npl_time_ms_to_ticks32(PICK_MS));
  } else if (ble_addr_cmp(&d.addr, &s_cand.addr) == 0) {
    if (d.rssi > s_cand.rssi) s_cand.rssi = d.rssi;
    if (in.name[0] && !s_cand.name[0]) snprintf(s_cand.name, sizeof(s_cand.name), "%s", in.name);
  } else if (d.rssi > s_cand.rssi + 6) {  // 확실히 더 가까운 키보드로 바꾼다
    s_cand.addr = d.addr;
    s_cand.rssi = d.rssi;
    snprintf(s_cand.name, sizeof(s_cand.name), "%s", in.name);
  }
}

void startScan() {
  if (!s_synced || !s_pairing) return;
  if (ble_gap_conn_active()) ble_gap_conn_cancel();  // CONNECT 사건(실패)이 오면 다시 여기로 온다
  if (ble_gap_disc_active()) return;
  memset(&s_cand, 0, sizeof(s_cand));
  setName("");
  ble_gap_disc_params dp;
  memset(&dp, 0, sizeof(dp));
  dp.passive = 0;  // 찾기 응답의 이름도 받는다
  dp.itvl = 0x50;
  dp.window = 0x30;
  dp.filter_duplicates = 0;
  const int rc = ble_gap_disc(s_own, BLE_HS_FOREVER, &dp, gapEvent, nullptr);
  if (rc != 0 && rc != BLE_HS_EALREADY) {
    ESP_LOGW(TAG, "찾기 시작 실패 %d", rc);
    ble_npl_callout_reset(&s_retry, ble_npl_time_ms_to_ticks32(RETRY_MS));
    return;
  }
  ESP_LOGI(TAG, "키보드 찾기 시작");
  setState(State::Searching);
}

void onRetry(ble_npl_event*) {
  if (s_pairing) {
    startScan();
  } else {
    waitForBonded();
  }
}

// ── 짝짓기 시작 · 그만두기(다른 작업이 청하고, 호스트 작업에서 돈다) ──

void onPairEvent(ble_npl_event*) {
  s_pairing = true;
  taskENTER_CRITICAL(&s_mux);
  s_info.paired = false;
  s_info.fails = 0;
  s_info.passkey = 0;
  taskEXIT_CRITICAL(&s_mux);
  if (s_conn != BLE_HS_CONN_HANDLE_NONE) {
    ble_gap_terminate(s_conn, BLE_ERR_REM_USER_CONN_TERM);  // 끊긴 뒤 찾기를 시작한다
    setState(State::Searching);
    return;
  }
  startScan();
}

void onStopEvent(ble_npl_event*) {
  if (!s_pairing) return;
  s_pairing = false;
  ble_npl_callout_stop(&s_pick);
  if (ble_gap_disc_active()) ble_gap_disc_cancel();
  if (ble_gap_conn_active()) ble_gap_conn_cancel();
  // 짝을 맺는 도중이면 끊는다(반쯤 맺은 연결로 남지 않게)
  if (s_conn != BLE_HS_CONN_HANDLE_NONE && !s_encrypted) ble_gap_terminate(s_conn, BLE_ERR_REM_USER_CONN_TERM);
  if (s_conn == BLE_HS_CONN_HANDLE_NONE) {
    setState(State::Idle);
    waitForBonded();  // 짝 기억이 있으면 Waiting
  } else {
    setState(s_state);  // pairing 깃발만 내린다
  }
}

// ── GATT 찾기: HID 서비스 → 특성 → 서술자 → 보고서 지도 → 보고서 참조 → 알림 켜기 ──

void fail(const char* what, int rc) {
  ESP_LOGW(TAG, "%s 실패 %d. 끊는다", what, rc);
  freeMap();
  if (s_conn != BLE_HS_CONN_HANDLE_NONE) ble_gap_terminate(s_conn, BLE_ERR_REM_USER_CONN_TERM);
}

void ready();
void subscribeNext();
void readRefNext();

// GATT 부름의 결과가 끊김이면 사슬을 멈춘다
bool broken(int status) {
  if (status == BLE_HS_ENOTCONN) s_broken = true;
  return s_broken;
}

int onCccdWritten(uint16_t conn, const ble_gatt_error* err, ble_gatt_attr*, void*) {
  if (conn != s_conn) return 0;  // 끊긴 옛 연결의 부름
  if (broken(err->status)) return 0;
  if (err->status != 0) ESP_LOGW(TAG, "알림 켜기 실패 %d(넘어간다)", err->status);
  ++s_step;
  subscribeNext();
  return 0;
}

void subscribeNext() {
  while (s_step < s_nkbd) {
    // s_kbd[s_step] 의 CCCD 를 찾는다
    for (int i = 0; i < s_nchr; ++i) {
      if (s_chr[i].val != s_kbd[s_step] || !s_chr[i].cccd) continue;
      static const uint8_t on[2] = {0x01, 0x00};
      const int rc = ble_gattc_write_flat(s_conn, s_chr[i].cccd, on, sizeof(on), onCccdWritten, nullptr);
      if (rc == 0 || broken(rc)) return;
      ESP_LOGW(TAG, "알림 켜기 시작 실패 %d", rc);
    }
    ++s_step;
  }
  ready();
}

void chooseReports() {
  if (s_broken) return;
  const hidmap::Keyboards kb = hidmap::keyboardInputs(s_map, s_mapLen);
  ESP_LOGI(TAG, "보고서 지도 %u바이트, 키보드 보고서 ID %d개", (unsigned)s_mapLen, kb.count);
  freeMap();
  s_nkbd = 0;
  for (int i = 0; i < s_nchr && s_nkbd < MAX_KBD; ++i) {
    const Chr& c = s_chr[i];
    if (c.uuid != UUID_REPORT || c.type != 1 || !(c.props & BLE_GATT_CHR_PROP_NOTIFY)) continue;
    // 지도에서 키보드를 못 찾으면(지도 읽기 실패) 입력 보고서를 모두 받는다. 키 꼴이 아니면 kb_report 가 버린다
    if (kb.count > 0 && !hidmap::has(kb, c.id)) continue;
    s_kbd[s_nkbd++] = c.val;
    ESP_LOGI(TAG, "키보드 보고서: 손잡이 %u, ID %u", c.val, c.id);
  }
  if (s_nkbd == 0) {
    fail("키보드 보고서 찾기", 0);
    return;
  }
  ble_gap_conn_desc d;
  if (ble_gap_conn_find(s_conn, &d) == 0) {
    s_kbdPeer = d.peer_id_addr;
    s_kbdKnown = true;
  }
  saveHandles();
  s_accept = true;
  s_step = 0;
  subscribeNext();
}

int onRefRead(uint16_t conn, const ble_gatt_error* err, ble_gatt_attr* attr, void* arg) {
  if (conn != s_conn) return 0;  // 끊긴 옛 연결의 부름
  if (broken(err->status)) return 0;
  const int i = (int)(intptr_t)arg;
  if (err->status == 0 && attr && i >= 0 && i < s_nchr) {
    uint8_t v[2] = {0, 0};
    const uint16_t n = OS_MBUF_PKTLEN(attr->om);
    os_mbuf_copydata(attr->om, 0, n < 2 ? n : 2, v);
    s_chr[i].id = v[0];
    s_chr[i].type = v[1];  // 1 입력, 2 출력, 3 기능
  }
  ++s_step;
  readRefNext();
  return 0;
}

void readRefNext() {
  for (; s_step < s_nchr; ++s_step) {
    if (s_chr[s_step].uuid != UUID_REPORT || !s_chr[s_step].ref) continue;
    const int rc = ble_gattc_read(s_conn, s_chr[s_step].ref, onRefRead, (void*)(intptr_t)s_step);
    if (rc == 0 || broken(rc)) return;
    ESP_LOGW(TAG, "보고서 참조 읽기 시작 실패 %d", rc);
  }
  chooseReports();
}

int onMapRead(uint16_t conn, const ble_gatt_error* err, ble_gatt_attr* attr, void*) {
  if (conn != s_conn) return 0;  // 끊긴 옛 연결의 부름
  if (broken(err->status)) return 0;
  if (err->status == 0 && attr && s_map) {
    const size_t off = attr->offset;
    size_t n = OS_MBUF_PKTLEN(attr->om);
    if (off < MAP_MAX) {
      if (off + n > MAP_MAX) n = MAP_MAX - off;  // 넘는 뒤쪽은 버린다(hidmap 은 잘린 지도도 앞까지 읽는다)
      os_mbuf_copydata(attr->om, 0, n, s_map + off);
      if (off + n > s_mapLen) s_mapLen = off + n;
    }
    return 0;
  }
  if (err->status != BLE_HS_EDONE) ESP_LOGW(TAG, "보고서 지도 읽기 %d(있는 만큼 쓴다)", err->status);
  s_step = 0;
  readRefNext();
  return 0;
}

void readMap() {
  int mapChr = -1;
  for (int i = 0; i < s_nchr; ++i)
    if (s_chr[i].uuid == UUID_REPORT_MAP) mapChr = i;
  freeMap();
  if (mapChr >= 0) s_map = (uint8_t*)malloc(MAP_MAX);
  if (mapChr >= 0 && s_map) {
    const int rc = ble_gattc_read_long(s_conn, s_chr[mapChr].val, 0, onMapRead, nullptr);
    if (rc == 0 || broken(rc)) return;
    ESP_LOGW(TAG, "보고서 지도 읽기 시작 실패 %d", rc);
  }
  s_step = 0;
  readRefNext();
}

int onDsc(uint16_t conn, const ble_gatt_error* err, uint16_t, const ble_gatt_dsc* dsc, void*) {
  if (conn != s_conn) return 0;  // 끊긴 옛 연결의 부름
  if (broken(err->status)) return 0;
  if (err->status == 0 && dsc) {
    if (dsc->uuid.u.type != BLE_UUID_TYPE_16) return 0;
    const uint16_t u = ble_uuid_u16(&dsc->uuid.u);
    if (u != UUID_REPORT_REF && u != UUID_CCCD) return 0;
    // 이 서술자는 손잡이가 바로 앞인 특성의 것이다
    int owner = -1;
    for (int i = 0; i < s_nchr; ++i)
      if (s_chr[i].val < dsc->handle && (owner < 0 || s_chr[i].val > s_chr[owner].val)) owner = i;
    if (owner < 0) return 0;
    if (u == UUID_REPORT_REF) s_chr[owner].ref = dsc->handle;
    if (u == UUID_CCCD) s_chr[owner].cccd = dsc->handle;
    return 0;
  }
  if (err->status != BLE_HS_EDONE) {
    fail("서술자 찾기", err->status);
    return 0;
  }
  readMap();
  return 0;
}

int onChr(uint16_t conn, const ble_gatt_error* err, const ble_gatt_chr* chr, void*) {
  if (conn != s_conn) return 0;  // 끊긴 옛 연결의 부름
  if (broken(err->status)) return 0;
  if (err->status == 0 && chr) {
    if (chr->uuid.u.type != BLE_UUID_TYPE_16) return 0;
    const uint16_t u = ble_uuid_u16(&chr->uuid.u);
    if ((u != UUID_REPORT && u != UUID_REPORT_MAP) || s_nchr >= MAX_CHR) return 0;
    Chr& c = s_chr[s_nchr++];
    memset(&c, 0, sizeof(c));
    c.def = chr->def_handle;
    c.val = chr->val_handle;
    c.uuid = u;
    c.props = chr->properties;
    return 0;
  }
  if (err->status != BLE_HS_EDONE) {
    fail("특성 찾기", err->status);
    return 0;
  }
  const int rc = ble_gattc_disc_all_dscs(s_conn, s_svcStart, s_svcEnd, onDsc, nullptr);
  if (rc != 0) fail("서술자 찾기 시작", rc);
  return 0;
}

int onSvc(uint16_t conn, const ble_gatt_error* err, const ble_gatt_svc* svc, void*) {
  if (conn != s_conn) return 0;  // 끊긴 옛 연결의 부름
  if (broken(err->status)) return 0;
  if (err->status == 0 && svc) {
    if (!s_svcStart) {  // 첫 HID 서비스만 본다
      s_svcStart = svc->start_handle;
      s_svcEnd = svc->end_handle;
    }
    return 0;
  }
  if (err->status != BLE_HS_EDONE || !s_svcStart) {
    fail("HID 서비스 찾기", err->status);
    return 0;
  }
  const int rc = ble_gattc_disc_all_chrs(s_conn, s_svcStart, s_svcEnd, onChr, nullptr);
  if (rc != 0) fail("특성 찾기 시작", rc);
  return 0;
}

void discover() {
  s_nchr = 0;
  s_svcStart = s_svcEnd = 0;
  setState(State::Discovering);
  static const ble_uuid16_t hid = BLE_UUID16_INIT(UUID_HID);
  const int rc = ble_gattc_disc_svc_by_uuid(s_conn, &hid.u, onSvc, nullptr);
  if (rc != 0) fail("HID 서비스 찾기 시작", rc);
}

// 다른 짝 기억은 지운다(새 키보드 하나만 기억한다)
void forgetOthers(const ble_addr_t& keep) {
  ble_addr_t peers[MYNEWT_VAL(BLE_STORE_MAX_BONDS)];
  int n = 0;
  if (ble_store_util_bonded_peers(peers, &n, MYNEWT_VAL(BLE_STORE_MAX_BONDS)) != 0) return;
  for (int i = 0; i < n; ++i)
    if (ble_addr_cmp(&peers[i], &keep) != 0) ble_gap_unpair(&peers[i]);
}

void ready() {
  if (s_broken || s_conn == BLE_HS_CONN_HANDLE_NONE) return;
  ESP_LOGI(TAG, "키보드 준비됨(보고서 %d개)", s_nkbd);
  if (s_pairing) {
    s_pairing = false;
    if (s_kbdKnown) forgetOthers(s_kbdPeer);
    taskENTER_CRITICAL(&s_mux);
    s_info.paired = true;
    taskEXIT_CRITICAL(&s_mux);
  }
  setState(State::Ready);
}

// ── GAP 사건 ──

int gapEvent(struct ble_gap_event* e, void*) {
  switch (e->type) {
    case BLE_GAP_EVENT_DISC:
      onDisc(e->disc);
      return 0;

    case BLE_GAP_EVENT_DISC_COMPLETE:
      if (s_pairing && !s_cand.have && !ble_gap_conn_active() && s_conn == BLE_HS_CONN_HANDLE_NONE) startScan();
      return 0;

    case BLE_GAP_EVENT_CONNECT:
      if (e->connect.status != 0) {
        ESP_LOGI(TAG, "붙기 못 함 %d", e->connect.status);
        ble_npl_callout_reset(&s_retry, ble_npl_time_ms_to_ticks32(s_pairing ? 100 : RETRY_MS));
        return 0;
      }
      s_conn = e->connect.conn_handle;
      s_broken = false;
      s_encrypted = false;
      s_accept = false;
      ESP_LOGI(TAG, "붙음(손잡이 %u). 암호화를 청한다", s_conn);
      setState(State::Securing);
      ble_gattc_exchange_mtu(s_conn, nullptr, nullptr);
      {
        const int rc = ble_gap_security_initiate(s_conn);
        if (rc != 0 && rc != BLE_HS_EALREADY) fail("암호화 청하기", rc);
      }
      return 0;

    case BLE_GAP_EVENT_DISCONNECT:
      ESP_LOGI(TAG, "끊김(까닭 0x%x)", e->disconnect.reason);
      if (s_accept || s_state == State::Ready) push(ItemKind::Disconnected);
      s_conn = BLE_HS_CONN_HANDLE_NONE;
      s_broken = true;
      s_encrypted = false;
      s_accept = false;
      freeMap();
      if (s_pairing) {
        startScan();
      } else {
        setState(State::Waiting);
        waitForBonded();
      }
      return 0;

    case BLE_GAP_EVENT_ENC_CHANGE: {
      if (e->enc_change.conn_handle != s_conn) return 0;
      ble_gap_conn_desc d;
      const bool found = ble_gap_conn_find(s_conn, &d) == 0;
      if (e->enc_change.status != 0) {
        ESP_LOGW(TAG, "암호화 실패 %d", e->enc_change.status);
        if (e->enc_change.status == ERR_PINKEY_MISSING && found && !s_pairing) {
          // 키보드가 다른 기기와 짝을 맺어 이 짝을 잊었다. 이쪽 기억도 지운다(다시 짝지어야 한다)
          ble_gap_unpair(&d.peer_id_addr);
          return 0;
        }
        if (s_pairing) {
          taskENTER_CRITICAL(&s_mux);
          ++s_info.fails;
          taskEXIT_CRITICAL(&s_mux);
        }
        fail("암호화", e->enc_change.status);
        return 0;
      }
      s_encrypted = true;
      // 같은 키보드가 다시 붙었으면 GATT 찾기가 끝나기 전에도 키를 받는다
      s_accept = s_kbdKnown && found && ble_addr_cmp(&d.peer_id_addr, &s_kbdPeer) == 0 && s_nkbd > 0;
      ESP_LOGI(TAG, "암호화됨(짝 %d). 보고서를 찾는다", found ? (int)d.sec_state.bonded : -1);
      discover();
      return 0;
    }

    case BLE_GAP_EVENT_PASSKEY_ACTION: {
      ble_sm_io io;
      memset(&io, 0, sizeof(io));
      io.action = e->passkey.params.action;
      if (!s_pairing) {
        // 짝짓기 화면이 아닐 때 온 짝 맺기는 받지 않는다(숫자를 보일 곳이 없다)
        ESP_LOGW(TAG, "짝짓기 중이 아닌데 짝 맺기를 청했다. 끊는다");
        ble_gap_terminate(e->passkey.conn_handle, BLE_ERR_REM_USER_CONN_TERM);
        return 0;
      }
      if (io.action == BLE_SM_IOACT_DISP) {
        io.passkey = esp_random() % 1000000;
        setPasskey(io.passkey);
        ESP_LOGI(TAG, "숫자를 화면에 보인다");
      } else if (io.action == BLE_SM_IOACT_NUMCMP) {
        io.numcmp_accept = 1;
      } else {
        ESP_LOGW(TAG, "모르는 짝 맺기 방식 %d", io.action);
        ble_gap_terminate(e->passkey.conn_handle, BLE_ERR_REM_USER_CONN_TERM);
        return 0;
      }
      const int rc = ble_sm_inject_io(e->passkey.conn_handle, &io);
      if (rc != 0) ESP_LOGW(TAG, "짝 맺기 값 넣기 실패 %d", rc);
      return 0;
    }

    case BLE_GAP_EVENT_REPEAT_PAIRING: {
      // 짝 기억이 있는 키보드가 다시 짝 맺기를 청했다. 짝짓기 중일 때만 옛 기억을 지우고 다시 맺는다
      if (!s_pairing) return BLE_GAP_REPEAT_PAIRING_IGNORE;
      ble_gap_conn_desc d;
      if (ble_gap_conn_find(e->repeat_pairing.conn_handle, &d) == 0) ble_store_util_delete_peer(&d.peer_id_addr);
      return BLE_GAP_REPEAT_PAIRING_RETRY;
    }

    case BLE_GAP_EVENT_NOTIFY_RX: {
      if (!s_accept || e->notify_rx.conn_handle != s_conn) return 0;
      bool mine = false;
      for (int i = 0; i < s_nkbd; ++i) mine = mine || s_kbd[i] == e->notify_rx.attr_handle;
      if (!mine) return 0;
      uint8_t buf[16];
      const uint16_t n = OS_MBUF_PKTLEN(e->notify_rx.om);
      const uint16_t take = n < sizeof(buf) ? n : sizeof(buf);
      os_mbuf_copydata(e->notify_rx.om, 0, take, buf);
      uint8_t mod = 0, keys[6];
      if (kbreport::decode(buf, take, mod, keys)) push(ItemKind::Report, mod, keys);
      return 0;
    }

    default:
      return 0;
  }
}

void onSync() {
  ble_hs_util_ensure_addr(0);
  ble_hs_id_infer_auto(0, &s_own);
  s_synced = true;
  ESP_LOGI(TAG, "NimBLE 준비(주소 종류 %u)", s_own);
  if (s_pairing) {
    startScan();
  } else {
    waitForBonded();
  }
}

void onReset(int reason) {
  ESP_LOGW(TAG, "NimBLE 다시 시작(까닭 %d)", reason);
  s_synced = false;
}

void hostTask(void*) {
  nimble_port_run();
  nimble_port_freertos_deinit();
}

}  // namespace

esp_err_t start(QueueHandle_t q) {
  memset(&s_info, 0, sizeof(s_info));
  s_info.state = State::Off;
  s_q = q;
  loadHandles();
  esp_err_t err = nimble_port_init();
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "NimBLE 켜기 실패 %s", esp_err_to_name(err));
    return err;
  }
  ble_hs_cfg.sync_cb = onSync;
  ble_hs_cfg.reset_cb = onReset;
  ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
  ble_hs_cfg.sm_io_cap = BLE_HS_IO_DISPLAY_ONLY;  // X4 가 숫자를 보이고 키보드로 친다
  ble_hs_cfg.sm_bonding = 1;
  ble_hs_cfg.sm_mitm = 1;
  ble_hs_cfg.sm_sc = 1;
  ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
  ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
  // 키보드가 묻는 GAP · GATT 에 답한다(답이 없으면 키보드가 30초 뒤 끊는다. Stick 에서 겪었다)
  ble_svc_gap_init();
  ble_svc_gatt_init();
  ble_svc_gap_device_name_set("PaperDeck X4");
  ble_store_config_init();

  ble_npl_eventq* q0 = nimble_port_get_dflt_eventq();
  ble_npl_event_init(&s_evPair, onPairEvent, nullptr);
  ble_npl_event_init(&s_evStop, onStopEvent, nullptr);
  ble_npl_callout_init(&s_pick, q0, onPick, nullptr);
  ble_npl_callout_init(&s_retry, q0, onRetry, nullptr);

  setState(State::Idle);
  nimble_port_freertos_init(hostTask);
  return ESP_OK;
}

void startPairing() {
  if (info().state == State::Off) return;
  ble_npl_eventq_put(nimble_port_get_dflt_eventq(), &s_evPair);
}

void stopPairing() {
  if (info().state == State::Off) return;
  ble_npl_eventq_put(nimble_port_get_dflt_eventq(), &s_evStop);
}

Info info() {
  taskENTER_CRITICAL(&s_mux);
  Info i = s_info;
  taskEXIT_CRITICAL(&s_mux);
  return i;
}

}  // namespace kbd
