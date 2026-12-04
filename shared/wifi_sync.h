#pragma once
//
// wifi_sync — 바뀐 메모를 Wi-Fi 로 맥(notes-bridge)에 보낸다. 맥가 메모 앱 PaperDeck 폴더에 넣는다.
//   ESP-NOW(키보드 받기)와 무선을 함께 쓴다. 붙어 있는 동안 채널이 공유기 것으로 바뀌므로
//   scan · send 는 받기를 멈춘 채(radio::pause(true)) 부르고, 끝나면 ESP-NOW 채널로 되돌린다.
//   멈춘 동안 친 글은 수신기가 들고 있다가(256개까지) 다시 보낸다.
//   무엇을 · 언제 보낼지는 sync_plan, 아는 Wi-Fi 는 wifi_store.
//   설계: docs/2026-12-03-notes-sync.md
//
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace wifisync {

struct Seen {
  std::string ssid;
  int rssi;
  bool open;   // 비밀번호 없는 Wi-Fi
  bool known;  // 기억한 Wi-Fi
};

enum class Outcome : uint8_t {
  Sent,            // 하나 이상 보냈고 남은 것이 없다
  NothingToSend,   // 붙었지만 보낼 것이 없었다
  NoKey,           // 기기에 열쇠(NotesSecret.h)가 없다
  NoKnownNetwork,  // 아는 Wi-Fi 가 없거나 잡히지 않는다
  ConnectFailed,   // 붙지 못했다(비밀번호 · 2.4 GHz · 신호)
  NoInternet,      // 붙었지만 인터넷이 안 된다(로그인 화면 Wi-Fi 등)
  Refused,         // 맥가 서명을 거절했다(열쇠가 다름)
  ServerDown,      // 맥 · 터널에 닿지 못했다
  NotesFailed,     // 맥 메모 앱이 실패했다(허락 등)
  Rejected,        // 맥가 메모 하나를 받지 않았다(400 · 413). 나머지는 보냈다
};

struct Report {
  Outcome what;
  int sent;   // 이번에 보낸 수
  int left;   // 아직 안 보낸 수
  bool more;  // 한 번의 시간(20초)이 다 되어 멈췄다. 곧 이어서 보낸다
};

// 켤 때 한 번: 저장 칸을 붙인 뒤. 보낸 기록을 읽고 안 보낸 메모를 센다.
// maxFileBytes: 메모 파일을 읽을 바이트 한도(0 = 끝까지). 넘는 파일은 통째로 읽지도 보내지도 않는다
// (X4 는 PSRAM 이 없어 큰 파일을 통째로 읽다가 메모리가 모자라 다시 켜진다, 2026-12-03 검토).
void begin(size_t maxFileBytes = 0);
// 보내는 길에 서버 시각으로 기기 시계를 새로 맞췄는가(한 번 읽으면 지워진다). 큰 고리가 시계 칩에 적는다.
bool takeClockSet();
bool hasKey();
// 메모를 저장한 뒤 부른다(어느 작업에서나). 보낼 것인지 다시 본다.
void noteSaved(int n, const std::string& text);
int pendingCount();
uint32_t lastFailMs();  // 마지막 실패 시각(켠 뒤 ms), 0 = 실패 없음
void markFailure();     // 보내기 앞 단계(저장)가 실패했다: 10분 뒤 다시 한다
// 큰 고리에서 몇 초마다 부른다(받기를 멈추지 않은 때). ESP-NOW 채널이 어긋났으면 되돌린다.
// 되돌리지 못하면 false(상태 막대에 "수신 채널 이상").
bool ensureChannel();

// ── 아래는 받기를 멈춘 채 main 작업에서 부른다 ──
std::vector<Seen> scan();                                       // 센 것부터
Report send(const std::string& ssid, const std::string& pass);  // 그 Wi-Fi 로 붙어 안 보낸 메모를 보낸다
// 찾아서 아는 Wi-Fi 중 센 것부터 2개까지 해 본다.
// quick: 시계 맞추기용(키를 치던 중일 수 있다). 가장 센 하나에 한 번만 붙어 본다(붙기 한도 15초).
// quick 이 아니면 인터넷이 안 되는 곳에서 60초 넘게 걸릴 수 있다.
Report sendAuto(bool quick = false);

const char* describe(const Report& r, char* buf, size_t cap);  // 화면에 보일 한 줄
const char* statusText(char* buf, size_t cap);  // 상태 막대용 "앱 3 남음" · "수신 채널 이상"(""이면 보이지 않음)

}  // namespace wifisync
