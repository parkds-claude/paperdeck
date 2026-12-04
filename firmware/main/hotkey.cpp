#include "hotkey.h"

#include "input/InputMethod.h"
#include "input/KeyMap.h"

namespace hotkey {

Key of(const memolink::Packet& p) {
  if (p.type != memolink::PacketType::Edit || (input::Command)p.cmd != input::Command::Shortcut) return Key::None;
  const uint8_t ctrl = input::MOD_LCTRL | input::MOD_RCTRL | input::MOD_LGUI | input::MOD_RGUI;
  if ((p.modifiers & ctrl) == 0) return Key::None;
  switch (p.shortcut) {
    case 'w':
    case 'W': return Key::Wifi;
    case '9': return Key::Wave;
    case 'r':
    case 'R': return Key::Refresh;
    default: return Key::None;
  }
}

}  // namespace hotkey
