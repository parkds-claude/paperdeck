#pragma once
//
// radio_rx — CoreInk 가 보낸 편집을 ESP-NOW 로 받는다(암호화 + 서명 확인).
//   - Hello(서명이 맞는 방송)를 받으면 그 CoreInk 를 짝으로 넣고 NVS 에 적는다.
//   - 짝의 Edit 는 같은 번호를 두 번 쓰지 않고(SeqFilter), 받을 때마다 Ack 를 돌려준다.
//   - 단추로 저장 · 끄기 · 메모 넘기기를 하기 전에 짝에게 조합 확정을 청한다(requestCommit).
//
#include <cstdint>
#include "esp_err.h"
#include "link/MemoLink.h"

namespace radio {

// 받아들인 Edit 와 Status 를 넘긴다(받기 작업에서 부른다).
typedef void (*PacketSink)(const memolink::Packet& p);

esp_err_t start(PacketSink sink);

// Ack 에 실을 화면 쪽 상태
void setLocal(uint8_t flags, uint8_t battery);

// 짝 CoreInk(Stick)에 조합 확정을 청한다(Commit 꾸러미, 2026-12-03). 확정 글자는 여느 편집으로 온다.
// 짝이 없거나 아직 아무것도 받지 못했으면(세션 번호를 모름) 보내지 않고 false.
bool requestCommit();

// 받기를 멈춘다(끄기 전). 멈춘 동안 온 편집은 Ack 없이 버린다 → CoreInk 가 들고 있다가 다시 보낸다.
void pause(bool on);

struct Info {
  bool paired;          // 짝지은 CoreInk 가 있다
  bool recent;          // 5초 안에 CoreInk 에서 무엇이든 받았다
  uint8_t peerFlags;    // CoreInk 의 한/영 · Caps · 키보드
  uint8_t peerBattery;  // CoreInk 전지 %
  uint32_t gaps;        // 빠진 편집 수(진단)
};
Info info();

}  // namespace radio
