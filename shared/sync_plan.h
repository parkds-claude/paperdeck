#pragma once
//
// sync_plan — 메모 앱 보내기에서 무엇을 · 언제 보낼지 정한다. ESP 머리 파일 없이 맥에서 시험한다(test/sync_test.cpp).
//   보낸 기록(/memo/.sent): 한 줄에 "번호 크기 지문(16진)". 글은 적지 않는다.
//   기록이 깨지면 읽을 수 있는 줄만 쓴다. 못 읽은 메모는 다시 보낸다(메모 앱의 같은 메모를 고칠 뿐이다).
//   설계: docs/2026-12-03-notes-sync.md
//
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace syncplan {

struct Sent {
  int n;
  uint32_t size;
  uint32_t hash;
};

std::vector<Sent> parseSent(const std::string& text);
std::string formatSent(const std::vector<Sent>& v);
bool needsSend(const std::vector<Sent>& v, int n, const std::string& text);
void markSent(std::vector<Sent>& v, int n, const std::string& text);

struct Timing {
  uint32_t idleMs = 60000;    // 마지막 키 뒤 이만큼 쉬면 저절로 보낸다
  uint32_t retryMs = 600000;  // 실패(Wi-Fi 없음 · 붙기 실패 · 서버 오류) 뒤 이만큼 기다린다
};

// 저절로 보낼 때인가. 시각은 켠 뒤 ms(한 바퀴 돌아도 뺄셈으로 견준다). lastFailMs 0 = 실패 없음.
bool dueAuto(bool pending, uint32_t nowMs, uint32_t lastKeyMs, uint32_t lastFailMs, const Timing& t);

// 보낼 본문: {"n":1,"name":"01_그래","text":"…"}. 깨진 UTF-8 은 � 로 바꾼다.
std::string memoJson(int n, const std::string& name, const std::string& text);

std::string toHex(const uint8_t* b, size_t len);  // 16진 소문자

// 보낼 만한 글인가: 빈칸 · 줄바꿈만 있으면 보내지 않는다(Ctrl+N 직후의 빈 메모가 메모 앱에 쌓이지 않게).
bool worthSending(const std::string& text);

}  // namespace syncplan
