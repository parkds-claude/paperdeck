// MemoLink(2판) 시험: 꾸러미 형식 · 서명 · 보내기 줄(Ack 를 받아야 뺀다) · 중복 거르기 · Hello.
#include "link/MemoLink.h"
#include <cstdio>
#include <cstring>

using namespace memolink;

static int g_pass = 0, g_fail = 0;
static void ok(bool cond, const char* label, int line) {
  if (cond) { ++g_pass; } else { ++g_fail; printf("FAIL  [%s] (줄 %d)\n", label, line); }
}
#define OK(cond, label) ok((cond), (label), __LINE__)

static const uint8_t MAC_A[6] = {0x14, 0x08, 0x08, 0x54, 0xA2, 0x50};
static const uint8_t MAC_B[6] = {0x44, 0x1B, 0xF6, 0x92, 0x8D, 0x28};
static uint8_t KEY[32];
static uint8_t KEY2[32];

static Packet edit(uint32_t cp) {
  Packet p;
  p.type = PacketType::Edit;
  p.textLen = 1;
  p.text[0] = cp;
  return p;
}

static Packet ackOf(const Packet& p) { return makeAck(p, 0, 77); }

static void testCodec() {
  uint8_t pmk[16], lmk[16];
  for (int i = 0; i < 16; ++i) { pmk[i] = (uint8_t)i; lmk[i] = (uint8_t)(100 + i); }
  makeTagKey(pmk, lmk, KEY);
  lmk[0] ^= 1;
  makeTagKey(pmk, lmk, KEY2);
  OK(memcmp(KEY, KEY2, 32) != 0, "열쇠가 다르면 서명 열쇠도 다름");

  Packet p;
  p.type = PacketType::Edit;
  p.session = 0xA1B2C3D4u;
  p.seq = 0x01020304u;
  p.flags = FLAG_KO | FLAG_CAPS;
  p.battery = 87;
  p.cmd = 14;
  p.shortcut = 's';
  p.modifiers = 0x01;
  p.textLen = 2;
  p.text[0] = 0xAC00;
  p.text[1] = 0x10FFFF;
  p.preedit = 0xD7A3;
  uint8_t b[WIRE_SIZE];
  encode(p, MAC_A, KEY, b);
  OK(b[0] == 'H' && b[1] == 'M' && b[2] == VERSION && b[3] == 1, "머리");
  OK(b[4] == 0xD4 && b[7] == 0xA1, "작은 끝 순서");
  Packet q;
  OK(decode(b, WIRE_SIZE, MAC_A, KEY, &q), "되읽기");
  OK(q.type == p.type && q.session == p.session && q.seq == p.seq && q.flags == p.flags &&
     q.battery == 87 && q.cmd == 14 && q.shortcut == 's' && q.modifiers == 1 && q.textLen == 2 &&
     q.text[0] == 0xAC00 && q.text[1] == 0x10FFFF && q.text[2] == 0 && q.preedit == 0xD7A3,
     "모든 칸 같음");

  OK(!decode(b, WIRE_SIZE, MAC_B, KEY, &q), "보낸 MAC 이 다르면 거절");
  OK(!decode(b, WIRE_SIZE, MAC_A, KEY2, &q), "열쇠가 다르면 거절");
  uint8_t c[WIRE_SIZE];
  for (size_t i = 0; i < WIRE_SIZE; ++i) {
    memcpy(c, b, WIRE_SIZE);
    c[i] ^= 0x40;
    if (decode(c, WIRE_SIZE, MAC_A, KEY, &q)) {
      OK(false, "한 바이트라도 바뀌면 거절");
      break;
    }
  }
  OK(!decode(b, WIRE_SIZE - 1, MAC_A, KEY, &q), "길이 짧음");
  OK(!decode(b, WIRE_SIZE + 1, MAC_A, KEY, &q), "길이 김");
  OK(!decode(nullptr, WIRE_SIZE, MAC_A, KEY, &q), "빈 자료");

  // 모양 검사(서명이 맞아도)
  Packet bad = p;
  bad.textLen = 5;
  encode(bad, MAC_A, KEY, c);
  OK(!decode(c, WIRE_SIZE, MAC_A, KEY, &q), "글자 수 5");
  bad = p;
  bad.text[0] = 0x110000;
  encode(bad, MAC_A, KEY, c);
  OK(!decode(c, WIRE_SIZE, MAC_A, KEY, &q), "유니코드 밖 글자");
  bad = p;
  bad.type = (PacketType)9;
  encode(bad, MAC_A, KEY, c);
  OK(!decode(c, WIRE_SIZE, MAC_A, KEY, &q), "모르는 종류");

  Packet a = makeAck(p, FLAG_KO, 42);
  OK(a.type == PacketType::Ack && a.session == p.session && a.seq == p.seq && a.cmd == (uint8_t)PacketType::Edit &&
     a.flags == FLAG_KO && a.battery == 42 && a.textLen == 0 && a.preedit == 0, "Ack 만들기");
}

// 조합 확정 요청(PaperDIY → Stick, 2026-12-03)
static void testCommit() {
  Packet c = makeCommit(77);
  OK(c.type == PacketType::Commit && c.session == 77 && c.seq == 0 && c.textLen == 0 && c.preedit == 0,
     "Commit 만들기");
  uint8_t b[WIRE_SIZE];
  encode(c, MAC_B, KEY, b);
  Packet q;
  OK(decode(b, WIRE_SIZE, MAC_B, KEY, &q) && q.type == PacketType::Commit && q.session == 77, "Commit 되읽기");
  OK(!decode(b, WIRE_SIZE, MAC_A, KEY, &q), "Commit: 보낸 MAC 이 다르면 거절");
  Packet bad = c;
  bad.type = (PacketType)6;
  encode(bad, MAC_B, KEY, b);
  OK(!decode(b, WIRE_SIZE, MAC_B, KEY, &q), "종류 6 은 모름");
}

static void testQueueAck() {
  TxQueue q(42);
  OK(q.push(edit('a')) && q.push(edit('b')), "두 개 넣음");
  OK(q.size() == 2 && q.lastSeq() == 2, "번호 1, 2");
  const Packet* p = q.next(10);
  OK(p && p->type == PacketType::Edit && p->seq == 1 && p->session == 42 && p->text[0] == 'a', "첫 꾸러미");
  Packet first = *p;
  OK(q.next(11) == nullptr, "결과 오기 전에는 다음 것 없음");
  q.sent(true, 12);
  OK(q.size() == 2 && !q.linkUp(), "전파 성공만으로는 빼지 않음");
  OK(q.next(13) == nullptr, "Ack 기다림");
  q.acked(ackOf(first), 14);
  OK(q.size() == 1 && q.linkUp() && q.peerBattery() == 77, "Ack → 빠짐, 연결됨, 화면 전지");
  p = q.next(14);
  OK(p && p->seq == 2, "둘째 꾸러미");
  Packet second = *p;
  q.acked(ackOf(first), 15);
  OK(q.size() == 1, "옛 Ack 는 무시");
  Packet other = ackOf(second);
  other.session = 43;
  q.acked(other, 15);
  OK(q.size() == 1, "다른 세션 Ack 는 무시");
  Packet asStatus = ackOf(second);
  asStatus.cmd = (uint8_t)PacketType::Status;
  q.acked(asStatus, 15);
  OK(q.size() == 1, "종류가 다른 Ack 는 무시");
  q.acked(ackOf(second), 16);  // 전파 결과보다 Ack 가 먼저 와도 된다
  OK(q.size() == 0, "Ack 먼저");
  q.sent(true, 17);
  OK(q.size() == 0, "늦은 전파 결과는 무시");
}

static void testRetry() {
  TxQueue q(1);
  q.push(edit('x'));
  const Packet* p = q.next(0);
  OK(p && p->seq == 1, "보냄");
  q.sent(false, 5);
  OK(q.size() == 1, "전파 실패해도 남음");
  OK(q.next(10) == nullptr, "기다리는 중(20ms)");
  p = q.next(25);
  OK(p && p->seq == 1, "다시 보냄");
  q.sent(true, 26);
  OK(q.next(26 + TxQueue::ACK_TIMEOUT_MS - 1) == nullptr, "Ack 기다림");
  OK(q.next(26 + TxQueue::ACK_TIMEOUT_MS) == nullptr, "Ack 시간 넘김 → 실패(40ms 기다림)");
  p = q.next(26 + TxQueue::ACK_TIMEOUT_MS + 40);
  OK(p && p->seq == 1, "Ack 없으면 다시 보냄");
  q.sent(false, 400);
  OK(!q.linkUp(), "세 번 실패 → 끊김");
  // 기다리는 시간은 1초를 넘지 않는다
  uint32_t t = 400;
  for (int i = 0; i < 10; ++i) {
    uint32_t start = t;
    while (!q.next(t) && t - start < 5000) ++t;
    OK(t - start <= TxQueue::MAX_BACKOFF_MS, "최대 1초");
    q.sent(false, t);
  }
  while (!(p = q.next(t)) && t < 100000) ++t;
  Packet last = *p;
  q.sent(true, t);
  q.acked(ackOf(last), t + 1);
  OK(q.size() == 0 && q.linkUp(), "결국 보내지고 다시 연결");

  // 전파 결과가 오지 않으면 500ms 뒤 곧바로 다시 보낸다
  TxQueue r(2);
  r.push(edit('y'));
  OK(r.next(0) != nullptr, "보냄");
  OK(r.next(TxQueue::SEND_TIMEOUT_MS - 1) == nullptr, "아직 기다림");
  const Packet* again = r.next(TxQueue::SEND_TIMEOUT_MS + 100);
  OK(again && again->seq == 1, "시간 넘김 → 다시 보냄");
}

// 검토에서 찾은 경우: 시간 넘김으로 다시 보낸 뒤 첫 보냄의 결과가 늦게 온다
static void testLateCallbacks() {
  TxQueue q(5);
  q.push(edit('1'));
  q.push(edit('2'));
  const Packet* p = q.next(0);
  Packet one = *p;
  OK(q.next(TxQueue::SEND_TIMEOUT_MS + 1) != nullptr, "1 다시 보냄");
  q.sent(true, 600);  // 첫 보냄의 늦은 결과
  q.sent(true, 601);  // 둘째 보냄의 결과
  OK(q.size() == 2, "결과가 둘 와도 빼지 않음");
  q.acked(ackOf(one), 602);
  OK(q.size() == 1, "Ack 로만 하나 뺌");
  p = q.next(603);
  OK(p && p->seq == 2 && p->text[0] == '2', "2 는 남아 있음");
  Packet two = *p;
  q.sent(false, 604);  // 늦은 실패 결과가 2 의 것으로 잘못 붙어도
  p = q.next(700);
  OK(p && p->seq == 2, "2 를 다시 보낼 뿐(중복은 받는 쪽이 거른다)");
  q.acked(ackOf(two), 701);
  OK(q.size() == 0, "끝");
}

static void testCapacity() {
  TxQueue q(3);
  for (int i = 0; i < TxQueue::CAPACITY; ++i) q.push(edit((uint32_t)('a' + i % 26)));
  OK(q.size() == TxQueue::CAPACITY, "가득");
  OK(!q.push(edit('z')), "넘치면 거절");
  OK(q.dropped() == 1, "버린 수");
  bool order = true;
  for (int i = 0; i < TxQueue::CAPACITY; ++i) {
    const Packet* p = q.next((uint32_t)i);
    if (!p || p->seq != (uint32_t)(i + 1)) { order = false; break; }
    Packet c = *p;
    q.sent(true, (uint32_t)i);
    q.acked(ackOf(c), (uint32_t)i);
    if (i == 10) q.push(edit('!'));
  }
  const Packet* last = q.next(1000);
  OK(order && last && last->text[0] == '!' && last->seq == (uint32_t)TxQueue::CAPACITY + 1, "차례 · 번호 유지");
}

static void testStatus() {
  TxQueue q(9);
  q.setStatus(FLAG_KO | FLAG_KEYBOARD, 55);
  OK(q.next(100) == nullptr, "쉰 지 2초 전");
  const Packet* s = q.next(TxQueue::STATUS_MS);
  OK(s && s->type == PacketType::Status && s->flags == (FLAG_KO | FLAG_KEYBOARD) && s->battery == 55 &&
     s->session == 9 && s->seq == 0, "살아 있음 알림");
  Packet st = *s;
  q.sent(true, TxQueue::STATUS_MS + 1);
  OK(!q.linkUp(), "알림도 Ack 를 받아야 연결");
  q.acked(ackOf(st), TxQueue::STATUS_MS + 2);
  OK(q.linkUp(), "알림 Ack → 연결");
  OK(q.next(TxQueue::STATUS_MS + 3) == nullptr, "알림 뒤 다시 2초 기다림");
  // 알림에 Ack 가 없으면 실패로 센다
  const Packet* s2 = q.next(2 * TxQueue::STATUS_MS + 2);
  OK(s2 != nullptr, "다음 알림");
  q.sent(true, 2 * TxQueue::STATUS_MS + 3);
  q.push(edit('k'));
  OK(q.next(2 * TxQueue::STATUS_MS + 10) == nullptr, "알림 Ack 기다리는 동안 편집은 기다림");
  const Packet* e = q.next(2 * TxQueue::STATUS_MS + 3 + TxQueue::ACK_TIMEOUT_MS + 20);
  OK(e && e->type == PacketType::Edit && e->seq == 1, "알림 실패 뒤 편집 보냄");
  Packet ee = *e;
  q.sent(true, 5000);
  q.acked(ackOf(ee), 5001);
  OK(q.size() == 0, "편집 보냄");
  const Packet* s3 = q.next(5001 + TxQueue::STATUS_MS);
  OK(s3 && s3->type == PacketType::Status && s3->seq == 1, "알림에 마지막 번호");
}

static void testHello() {
  TxQueue q(11);
  OK(q.helloDue(0), "켜자마자 Hello");
  q.helloSent(0);
  OK(!q.helloDue(TxQueue::HELLO_MS - 1) && q.helloDue(TxQueue::HELLO_MS), "1초마다");
  q.helloSent(TxQueue::HELLO_MS);
  q.push(edit('h'));
  const Packet* p = q.next(TxQueue::HELLO_MS);
  Packet c = *p;
  q.sent(true, TxQueue::HELLO_MS + 1);
  q.acked(ackOf(c), TxQueue::HELLO_MS + 2);
  OK(q.linkUp() && !q.helloDue(10 * TxQueue::HELLO_MS), "연결되면 Hello 안 함");
}

static void testSeqFilter() {
  SeqFilter f;
  OK(f.check(7, 1) == SeqFilter::Accept, "첫 꾸러미");
  OK(f.check(7, 1) == SeqFilter::Duplicate, "같은 번호 다시");
  OK(f.check(7, 2) == SeqFilter::Accept, "다음 번호");
  OK(f.check(7, 1) == SeqFilter::Duplicate, "옛 번호");
  OK(f.check(7, 5) == SeqFilter::Accept && f.gaps() == 2, "빠진 번호 3, 4");
  OK(f.check(8, 1) == SeqFilter::Accept, "CoreInk 다시 켜짐 → 새 세션");
  OK(f.check(8, 1) == SeqFilter::Duplicate, "새 세션 중복");
  SeqFilter g;
  OK(g.check(7, 40) == SeqFilter::Accept, "PaperDIY 가 다시 켜진 뒤 중간 번호도 받음");
  OK(g.check(7, 41) == SeqFilter::Accept && g.gaps() == 0, "이어짐");
}

int main() {
  testCodec();
  testCommit();
  testQueueAck();
  testRetry();
  testLateCallbacks();
  testCapacity();
  testStatus();
  testHello();
  testSeqFilter();
  printf("결과: %d PASS, %d FAIL\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
