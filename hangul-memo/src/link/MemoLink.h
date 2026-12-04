#pragma once
//
// MemoLink(2판) — CoreInk(키보드 수신기)와 PaperDIY(화면)가 주고받는 꾸러미와 규칙.
//
// CoreInk 가 한글 조합까지 끝내고, 편집기가 할 일(InputMethod::Output)만 보낸다.
//   - 꾸러미마다 서명(HMAC-SHA256 앞 8바이트, 보낸 기기 MAC 포함)을 붙인다.
//     ESP-NOW 암호화와 따로, 남이 꾸러미를 꾸며 넣지 못하게 한다.
//   - 보내는 쪽(TxQueue): 한 번에 하나씩 보내고, 받는 쪽의 "받았음"(Ack)이 와야 뺀다.
//     전파 확인(ESP-NOW 송신 성공)만으로는 빼지 않는다(받는 쪽이 못 풀었을 수 있다).
//     답이 없으면 기다렸다 다시 보낸다. 글자를 버리지 않는다.
//   - 받는 쪽(SeqFilter): 같은 번호를 두 번 받으면 버리고, 그래도 Ack 는 보낸다.
//   - 받는 쪽이 아직 보낸 쪽을 모르면(처음), 보낸 쪽이 Hello 를 방송한다.
//     받는 쪽은 서명을 확인하고 그 MAC 을 짝으로 넣는다.
//   - 받는 쪽은 단추로 저장 · 끄기 · 메모 넘기기를 하기 전에 Commit 을 보낸다.
//     보낸 쪽은 조합 중인 글자를 확정해 여느 편집처럼 보낸다(2026-12-03).
// 하드웨어에 기대지 않는다(맥에서 g++ 로 시험한다).
//
#include <cstddef>
#include <cstdint>

namespace memolink {

const uint8_t MAGIC0 = 'H';
const uint8_t MAGIC1 = 'M';
const uint8_t VERSION = 2;
const size_t BODY_SIZE = 38;
const size_t TAG_SIZE = 8;
const size_t WIRE_SIZE = BODY_SIZE + TAG_SIZE;  // 46

enum class PacketType : uint8_t {
  Edit = 1,    // CoreInk → PaperDIY: 편집 한 번(글자 · 명령 · 조합 글자)
  Status = 2,  // CoreInk → PaperDIY: 살아 있음(2초마다, 보낼 편집이 없을 때)
  Ack = 3,     // PaperDIY → CoreInk: 받았음. session · seq 는 받은 꾸러미의 것, cmd 는 받은 종류
  Hello = 4,   // CoreInk → 방송: 나를 짝으로 넣어 달라(서명으로 확인)
  Commit = 5,  // PaperDIY → CoreInk: 조합 중인 글자를 확정해 보내 달라. session 은 받는 CoreInk 의 것
};

enum : uint8_t {
  FLAG_KO = 0x01,             // 한글 모드
  FLAG_CAPS = 0x02,           // Caps Lock
  FLAG_KEYBOARD = 0x04,       // 키보드가 붙어 있다
  FLAG_MODE_CHANGED = 0x08,   // 이 편집에서 한/영이 바뀌었다
};

const uint8_t BATTERY_UNKNOWN = 255;

struct Packet {
  PacketType type;
  uint32_t session;  // CoreInk 가 켜질 때마다 새로 뽑는 수
  uint32_t seq;      // Edit: 1 부터 하나씩. Status: 마지막으로 매긴 Edit 번호
  uint8_t flags;
  uint8_t battery;   // 보낸 기기 전지 %, 모르면 BATTERY_UNKNOWN
  uint8_t cmd;       // Edit: input::Command 값. Ack: 받은 꾸러미 종류
  char shortcut;
  uint8_t modifiers;
  uint8_t textLen;   // 0..4
  uint32_t text[4];
  uint32_t preedit;
  Packet()
      : type(PacketType::Edit), session(0), seq(0), flags(0), battery(BATTERY_UNKNOWN), cmd(0),
        shortcut(0), modifiers(0), textLen(0), text(), preedit(0) {}
};

// 서명 열쇠(32바이트)를 ESP-NOW 열쇠 둘에서 만든다.
void makeTagKey(const uint8_t pmk[16], const uint8_t lmk[16], uint8_t out[32]);

// 꾸러미를 바이트로(작은 끝 순서 + 서명). senderMac = 보내는 기기(나)의 Wi-Fi MAC.
void encode(const Packet& p, const uint8_t senderMac[6], const uint8_t key[32], uint8_t out[WIRE_SIZE]);
// 바이트를 꾸러미로. senderMac = 받은 꾸러미를 보낸 기기의 MAC. 모양 · 서명이 틀리면 false.
bool decode(const uint8_t* data, size_t len, const uint8_t senderMac[6], const uint8_t key[32], Packet* out);

// 받은 꾸러미에 대한 Ack. flags · battery 는 받는 쪽(화면) 상태.
Packet makeAck(const Packet& received, uint8_t flags, uint8_t battery);

// 조합 확정 요청. session = 마지막으로 받은 CoreInk 꾸러미의 session(다르면 CoreInk 가 버린다).
Packet makeCommit(uint32_t session);

class TxQueue {
 public:
  static const int CAPACITY = 256;          // 화면이 꺼져 있어도 편집 256번까지 모아 둔다
  static const uint32_t SEND_TIMEOUT_MS = 500;  // 송신 결과(전파)가 이만큼 안 오면 실패로 본다
  static const uint32_t ACK_TIMEOUT_MS = 300;   // 송신 성공 뒤 Ack 가 이만큼 안 오면 실패로 본다
  static const uint32_t STATUS_MS = 2000;   // 쉬는 동안 살아 있음 알림 간격
  static const uint32_t HELLO_MS = 1000;    // 끊겨 있는 동안 Hello 방송 간격
  static const uint32_t MAX_BACKOFF_MS = 1000;
  static const int DOWN_AFTER = 3;          // 잇달아 이만큼 실패하면 끊김으로 본다

  explicit TxQueue(uint32_t session);

  // Edit 꾸러미를 넣는다. session · seq 를 매긴다. 가득 차면 false(그 편집은 버려진다).
  bool push(const Packet& edit);

  // 지금 보낼 꾸러미. 없으면 nullptr. 돌려준 뒤에는 sent() · acked() 를 기다린다.
  // 보낼 Edit 가 없고 쉰 지 STATUS_MS 가 지났으면 Status 를 돌려준다.
  const Packet* next(uint32_t nowMs);

  // ESP-NOW 송신 결과(전파). 어느 보냄의 결과인지 알 수 없으므로 빼지는 않는다.
  void sent(bool ok, uint32_t nowMs);

  // 받는 쪽의 Ack. 보내고 있는 꾸러미와 맞으면 뺀다(Edit). 맞지 않으면 무시한다.
  void acked(const Packet& ack, uint32_t nowMs);

  // 끊겨 있어 Hello 를 방송할 때인가. 보냈으면 helloSent().
  bool helloDue(uint32_t nowMs) const;
  void helloSent(uint32_t nowMs);

  // Status 꾸러미에 실을 값(한/영 · Caps · 키보드 · 전지).
  void setStatus(uint8_t flags, uint8_t battery);

  int size() const { return count_; }
  bool linkUp() const { return linkUp_; }
  uint32_t lastSeq() const { return seq_; }
  uint32_t dropped() const { return dropped_; }
  uint8_t peerBattery() const { return peerBattery_; }  // 화면 전지(Ack 로 받음)

 private:
  void fail(uint32_t now, bool immediate);

  Packet buf_[CAPACITY];
  int head_;
  int count_;
  uint32_t session_;
  uint32_t seq_;
  bool inFlight_;
  bool inFlightStatus_;
  bool awaitingAck_;
  uint32_t inFlightSeq_;
  uint32_t inFlightSince_;
  uint32_t ackDeadline_;
  uint32_t retryAt_;
  uint32_t lastActivity_;
  uint32_t lastHello_;
  bool helloEver_;
  int failures_;
  bool linkUp_;
  uint32_t dropped_;
  uint8_t peerBattery_;
  Packet status_;
};

class SeqFilter {
 public:
  enum Result { Accept, Duplicate };
  SeqFilter() : hasSession_(false), session_(0), last_(0), gaps_(0) {}
  // Edit 꾸러미 하나를 본다. 처음 보는 session 이면 새로 시작한다.
  Result check(uint32_t session, uint32_t seq);
  uint32_t gaps() const { return gaps_; }  // 빠진 Edit 수 누계(진단용)

 private:
  bool hasSession_;
  uint32_t session_;
  uint32_t last_;
  uint32_t gaps_;
};

}  // namespace memolink
