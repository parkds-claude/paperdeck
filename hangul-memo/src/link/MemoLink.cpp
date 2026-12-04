#include "link/MemoLink.h"

#include <cstring>

#include "link/Sha256.h"

namespace memolink {

namespace {

void put32(uint8_t* p, uint32_t v) {
  p[0] = (uint8_t)(v & 0xFF);
  p[1] = (uint8_t)((v >> 8) & 0xFF);
  p[2] = (uint8_t)((v >> 16) & 0xFF);
  p[3] = (uint8_t)((v >> 24) & 0xFF);
}

uint32_t get32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// 바이트 자리
const int OFF_TYPE = 3, OFF_SESSION = 4, OFF_SEQ = 8, OFF_FLAGS = 12, OFF_BATTERY = 13, OFF_CMD = 14,
          OFF_SHORTCUT = 15, OFF_MODS = 16, OFF_LEN = 17, OFF_TEXT = 18, OFF_PREEDIT = 34;

void tagOf(const uint8_t body[BODY_SIZE], const uint8_t mac[6], const uint8_t key[32], uint8_t out[TAG_SIZE]) {
  uint8_t msg[BODY_SIZE + 6];
  memcpy(msg, body, BODY_SIZE);
  memcpy(msg + BODY_SIZE, mac, 6);
  uint8_t full[32];
  hmacSha256(key, 32, msg, sizeof(msg), full);
  memcpy(out, full, TAG_SIZE);
}

bool sameTag(const uint8_t* a, const uint8_t* b) {
  uint8_t diff = 0;  // 시간 차이로 서명을 맞혀 보지 못하게 끝까지 견준다
  for (size_t i = 0; i < TAG_SIZE; ++i) diff = (uint8_t)(diff | (a[i] ^ b[i]));
  return diff == 0;
}

bool validType(uint8_t t) { return t >= (uint8_t)PacketType::Edit && t <= (uint8_t)PacketType::Commit; }

}  // namespace

void makeTagKey(const uint8_t pmk[16], const uint8_t lmk[16], uint8_t out[32]) {
  static const char LABEL[] = "memolink-tag-v2";
  Sha256 h;
  h.update((const uint8_t*)LABEL, sizeof(LABEL) - 1);
  h.update(pmk, 16);
  h.update(lmk, 16);
  h.finish(out);
}

void encode(const Packet& p, const uint8_t senderMac[6], const uint8_t key[32], uint8_t out[WIRE_SIZE]) {
  out[0] = MAGIC0;
  out[1] = MAGIC1;
  out[2] = VERSION;
  out[OFF_TYPE] = (uint8_t)p.type;
  put32(out + OFF_SESSION, p.session);
  put32(out + OFF_SEQ, p.seq);
  out[OFF_FLAGS] = p.flags;
  out[OFF_BATTERY] = p.battery;
  out[OFF_CMD] = p.cmd;
  out[OFF_SHORTCUT] = (uint8_t)p.shortcut;
  out[OFF_MODS] = p.modifiers;
  out[OFF_LEN] = p.textLen;
  for (int i = 0; i < 4; ++i) put32(out + OFF_TEXT + 4 * i, p.text[i]);
  put32(out + OFF_PREEDIT, p.preedit);
  tagOf(out, senderMac, key, out + BODY_SIZE);
}

bool decode(const uint8_t* d, size_t len, const uint8_t senderMac[6], const uint8_t key[32], Packet* out) {
  if (d == nullptr || out == nullptr || len != WIRE_SIZE) return false;
  uint8_t tag[TAG_SIZE];
  tagOf(d, senderMac, key, tag);
  if (!sameTag(tag, d + BODY_SIZE)) return false;
  if (d[0] != MAGIC0 || d[1] != MAGIC1 || d[2] != VERSION) return false;
  if (!validType(d[OFF_TYPE]) || d[OFF_LEN] > 4) return false;
  Packet p;
  p.type = (PacketType)d[OFF_TYPE];
  p.session = get32(d + OFF_SESSION);
  p.seq = get32(d + OFF_SEQ);
  p.flags = d[OFF_FLAGS];
  p.battery = d[OFF_BATTERY];
  p.cmd = d[OFF_CMD];
  p.shortcut = (char)d[OFF_SHORTCUT];
  p.modifiers = d[OFF_MODS];
  p.textLen = d[OFF_LEN];
  for (int i = 0; i < 4; ++i) {
    p.text[i] = get32(d + OFF_TEXT + 4 * i);
    if (p.text[i] > 0x10FFFF) return false;
  }
  p.preedit = get32(d + OFF_PREEDIT);
  if (p.preedit > 0x10FFFF) return false;
  *out = p;
  return true;
}

Packet makeAck(const Packet& received, uint8_t flags, uint8_t battery) {
  Packet a;
  a.type = PacketType::Ack;
  a.session = received.session;
  a.seq = received.seq;
  a.cmd = (uint8_t)received.type;
  a.flags = flags;
  a.battery = battery;
  return a;
}

Packet makeCommit(uint32_t session) {
  Packet c;
  c.type = PacketType::Commit;
  c.session = session;
  return c;
}

// ── TxQueue ──

TxQueue::TxQueue(uint32_t session)
    : head_(0), count_(0), session_(session), seq_(0), inFlight_(false), inFlightStatus_(false),
      awaitingAck_(false), inFlightSeq_(0), inFlightSince_(0), ackDeadline_(0), retryAt_(0),
      lastActivity_(0), lastHello_(0), helloEver_(false), failures_(0), linkUp_(false), dropped_(0),
      peerBattery_(BATTERY_UNKNOWN) {
  status_.type = PacketType::Status;
  status_.session = session;
}

bool TxQueue::push(const Packet& edit) {
  if (count_ >= CAPACITY) {
    ++dropped_;
    return false;
  }
  Packet p = edit;
  p.type = PacketType::Edit;
  p.session = session_;
  p.seq = ++seq_;
  buf_[(head_ + count_) % CAPACITY] = p;
  ++count_;
  return true;
}

void TxQueue::fail(uint32_t now, bool immediate) {
  inFlight_ = false;
  awaitingAck_ = false;
  if (++failures_ >= DOWN_AFTER) linkUp_ = false;
  if (immediate) {
    retryAt_ = now;
    return;
  }
  int shift = failures_ - 1;
  if (shift > 6) shift = 6;
  uint32_t backoff = 20u << shift;  // 20, 40, 80 … ms
  if (backoff > MAX_BACKOFF_MS) backoff = MAX_BACKOFF_MS;
  retryAt_ = now + backoff;
}

const Packet* TxQueue::next(uint32_t now) {
  if (inFlight_) {
    if (awaitingAck_) {
      if ((int32_t)(now - ackDeadline_) < 0) return nullptr;
      // 받았음이 오지 않았다. 알림이면 편집을 막지 않게 곧바로, 편집이면 기다렸다 다시.
      fail(now, inFlightStatus_);
    } else {
      if (now - inFlightSince_ < SEND_TIMEOUT_MS) return nullptr;
      fail(now, true);  // 전파 결과도 오지 않았다: 곧바로 다시 보낸다
    }
  }
  if ((int32_t)(now - retryAt_) < 0) return nullptr;
  if (count_ > 0) {
    inFlight_ = true;
    inFlightStatus_ = false;
    awaitingAck_ = false;
    inFlightSeq_ = buf_[head_].seq;
    inFlightSince_ = now;
    return &buf_[head_];
  }
  if (now - lastActivity_ >= STATUS_MS) {
    status_.seq = seq_;
    inFlight_ = true;
    inFlightStatus_ = true;
    awaitingAck_ = false;
    inFlightSeq_ = status_.seq;
    inFlightSince_ = now;
    lastActivity_ = now;
    return &status_;
  }
  return nullptr;
}

void TxQueue::sent(bool ok, uint32_t now) {
  // 어느 보냄의 결과인지 모른다. 보내는 중이고 아직 결과를 받지 않았을 때만 본다.
  if (!inFlight_ || awaitingAck_) return;
  if (ok) {
    awaitingAck_ = true;
    ackDeadline_ = now + ACK_TIMEOUT_MS;
  } else {
    fail(now, false);
  }
}

void TxQueue::acked(const Packet& ack, uint32_t now) {
  if (!inFlight_ || ack.type != PacketType::Ack || ack.session != session_ || ack.seq != inFlightSeq_) return;
  const uint8_t want = (uint8_t)(inFlightStatus_ ? PacketType::Status : PacketType::Edit);
  if (ack.cmd != want) return;
  inFlight_ = false;
  awaitingAck_ = false;
  failures_ = 0;
  linkUp_ = true;
  retryAt_ = now;
  lastActivity_ = now;
  peerBattery_ = ack.battery;
  if (!inFlightStatus_ && count_ > 0) {
    head_ = (head_ + 1) % CAPACITY;
    --count_;
  }
}

bool TxQueue::helloDue(uint32_t now) const {
  if (linkUp_) return false;
  return !helloEver_ || now - lastHello_ >= HELLO_MS;
}

void TxQueue::helloSent(uint32_t now) {
  helloEver_ = true;
  lastHello_ = now;
}

void TxQueue::setStatus(uint8_t flags, uint8_t battery) {
  status_.flags = flags;
  status_.battery = battery;
}

// ── SeqFilter ──

SeqFilter::Result SeqFilter::check(uint32_t session, uint32_t seq) {
  if (!hasSession_ || session != session_) {
    hasSession_ = true;
    session_ = session;
    last_ = seq;
    return Accept;
  }
  if (seq <= last_) return Duplicate;
  gaps_ += seq - last_ - 1;
  last_ = seq;
  return Accept;
}

}  // namespace memolink
