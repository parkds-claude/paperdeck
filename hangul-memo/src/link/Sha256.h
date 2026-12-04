#pragma once
//
// Sha256 — SHA-256 과 HMAC-SHA256(RFC 2104). 꾸러미 서명에 쓴다.
// 맥 시험과 두 기기가 같은 코드를 쓰도록 순수 C++ 로 둔다.
//
#include <cstddef>
#include <cstdint>

namespace memolink {

class Sha256 {
 public:
  Sha256();
  void update(const uint8_t* data, size_t len);
  void finish(uint8_t out[32]);

 private:
  void block(const uint8_t* p);
  uint32_t h_[8];
  uint8_t buf_[64];
  size_t bufLen_;
  uint64_t total_;
};

void sha256(const uint8_t* data, size_t len, uint8_t out[32]);
void hmacSha256(const uint8_t* key, size_t keyLen, const uint8_t* msg, size_t msgLen, uint8_t out[32]);

}  // namespace memolink
