// SHA-256 · HMAC-SHA256 시험(FIPS 180-2 예, RFC 4231 시험 묶음 1 · 2 · 6 · 7).
#include "link/Sha256.h"
#include <cstdio>
#include <cstring>
#include <string>

using namespace memolink;

static int g_pass = 0, g_fail = 0;
static std::string hex(const uint8_t* p, size_t n) {
  static const char* d = "0123456789abcdef";
  std::string s;
  for (size_t i = 0; i < n; ++i) { s += d[p[i] >> 4]; s += d[p[i] & 15]; }
  return s;
}
static void eq(const std::string& got, const char* want, const char* label) {
  if (got == want) { ++g_pass; } else { ++g_fail; printf("FAIL  [%s] %s  기대=%s\n", label, got.c_str(), want); }
}
static std::string sha(const std::string& s) {
  uint8_t out[32];
  sha256((const uint8_t*)s.data(), s.size(), out);
  return hex(out, 32);
}
static std::string hmac(const std::string& k, const std::string& m) {
  uint8_t out[32];
  hmacSha256((const uint8_t*)k.data(), k.size(), (const uint8_t*)m.data(), m.size(), out);
  return hex(out, 32);
}

int main() {
  eq(sha(""), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "빈 글");
  eq(sha("abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "abc");
  eq(sha("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
     "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1", "448비트");
  // 여러 번 나눠 넣어도 같다
  {
    Sha256 h;
    std::string a(1000, 'a');
    for (int i = 0; i < 1000; ++i) h.update((const uint8_t*)a.data(), a.size());
    uint8_t out[32];
    h.finish(out);
    eq(hex(out, 32), "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0", "a 백만 개");
  }
  eq(hmac(std::string(20, '\x0b'), "Hi There"),
     "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7", "RFC4231 1");
  eq(hmac("Jefe", "what do ya want for nothing?"),
     "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843", "RFC4231 2");
  eq(hmac(std::string(131, '\xaa'), "Test Using Larger Than Block-Size Key - Hash Key First"),
     "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54", "RFC4231 6");
  eq(hmac(std::string(131, '\xaa'),
          "This is a test using a larger than block-size key and a larger than block-size data. "
          "The key needs to be hashed before being used by the HMAC algorithm."),
     "9b09ffa71b942fcb27635fbcd5b0e944bfdc63644f0713938a7f51535c3a35e2", "RFC4231 7");
  printf("결과: %d PASS, %d FAIL\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
