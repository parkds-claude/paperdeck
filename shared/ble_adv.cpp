#include "ble_adv.h"

#include <cstring>

namespace bleadv {

namespace {

const uint8_t AD_FLAGS = 0x01;
const uint8_t AD_UUID16_SOME = 0x02;
const uint8_t AD_UUID16_ALL = 0x03;
const uint8_t AD_NAME_SHORT = 0x08;
const uint8_t AD_NAME_FULL = 0x09;
const uint8_t AD_APPEARANCE = 0x19;
const uint8_t FLAG_LIMITED = 0x01;
const uint8_t FLAG_GENERAL = 0x02;
const uint16_t UUID_HID = 0x1812;
const uint16_t LOOK_HID = 0x03C0;
const uint16_t LOOK_KEYBOARD = 0x03C1;

void copyName(char* dst, size_t cap, const uint8_t* src, size_t len) {
  if (len >= cap) len = cap - 1;
  memcpy(dst, src, len);
  dst[len] = 0;
}

}  // namespace

Info parse(const uint8_t* data, size_t len) {
  Info in;
  memset(&in, 0, sizeof(in));
  bool fullName = false;
  size_t i = 0;
  while (data && i < len) {
    const size_t n = data[i];  // 종류 1바이트 + 자료
    if (n == 0 || i + 1 + n > len) break;
    const uint8_t type = data[i + 1];
    const uint8_t* d = data + i + 2;
    const size_t dlen = n - 1;
    switch (type) {
      case AD_FLAGS:
        if (dlen >= 1) in.discoverable = (d[0] & (FLAG_LIMITED | FLAG_GENERAL)) != 0;
        break;
      case AD_UUID16_SOME:
      case AD_UUID16_ALL:
        for (size_t k = 0; k + 1 < dlen; k += 2) {
          if ((uint16_t)(d[k] | (d[k + 1] << 8)) == UUID_HID) in.hidService = true;
        }
        break;
      case AD_APPEARANCE:
        if (dlen >= 2) in.appearance = (uint16_t)(d[0] | (d[1] << 8));
        break;
      case AD_NAME_FULL:
        copyName(in.name, sizeof(in.name), d, dlen);
        fullName = true;
        break;
      case AD_NAME_SHORT:
        if (!fullName) copyName(in.name, sizeof(in.name), d, dlen);
        break;
      default:
        break;
    }
    i += 1 + n;
  }
  return in;
}

bool isPairingKeyboard(const Info& in) {
  if (!in.discoverable) return false;
  if (in.appearance == LOOK_KEYBOARD) return true;
  return in.hidService && (in.appearance == 0 || in.appearance == LOOK_HID);
}

}  // namespace bleadv
