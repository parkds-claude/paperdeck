#include "input/InputMethod.h"
#include "input/KeyMap.h"

namespace input {

namespace {

void addText(Output& o, uint32_t cp) {
  if (cp != 0 && o.textLen < Output::MAX_TEXT) o.text[o.textLen++] = cp;
}

Command commandOf(KeyKind k) {
  switch (k) {
    case KeyKind::Enter: return Command::Enter;
    case KeyKind::Backspace: return Command::Backspace;
    case KeyKind::Delete: return Command::Delete;
    case KeyKind::Tab: return Command::Tab;
    case KeyKind::Escape: return Command::Escape;
    case KeyKind::Left: return Command::Left;
    case KeyKind::Right: return Command::Right;
    case KeyKind::Up: return Command::Up;
    case KeyKind::Down: return Command::Down;
    case KeyKind::Home: return Command::Home;
    case KeyKind::End: return Command::End;
    case KeyKind::PageUp: return Command::PageUp;
    case KeyKind::PageDown: return Command::PageDown;
    default: return Command::None;
  }
}

}  // namespace

InputMethod::InputMethod(const Options& opt) : opt_(opt), mode_(Mode::En), caps_(false) {}

Output InputMethod::flush() {
  Output o;
  addText(o, ime_.flush());
  return o;
}

Output InputMethod::setMode(Mode m) {
  if (m == mode_) {
    Output o;
    o.preedit = ime_.composing();
    return o;
  }
  Output o = flush();
  mode_ = m;
  o.modeChanged = true;
  return o;
}

Output InputMethod::key(const KeyDown& k) {
  const uint8_t mods = k.modifiers;
  const bool shift = (mods & (MOD_LSHIFT | MOD_RSHIFT)) != 0;
  // 단축키 수정 키. 오른쪽 Alt 를 한/영으로 쓰면 빼서, 떼기 전에 친 다음 글자가 살게 한다.
  uint8_t shortcutMask = MOD_LCTRL | MOD_RCTRL | MOD_LGUI | MOD_RGUI | MOD_LALT;
  if (!opt_.toggleRightAlt) shortcutMask |= MOD_RALT;
  const bool shortcutHeld = (mods & shortcutMask) != 0;

  const Key key = mapUsage(k.usage, shift);

  // ── 한/영 전환 ──
  bool toggle = false;
  if (key.kind == KeyKind::Lang && opt_.toggleLang1) toggle = true;
  if (k.usage == USAGE_RALT && opt_.toggleRightAlt) toggle = true;
  if (key.kind == KeyKind::CapsLock && opt_.toggleCapsLock) toggle = true;
  if (k.usage == USAGE_SPACE && opt_.toggleShiftSpace && shift && !shortcutHeld) toggle = true;
  if (toggle) return setMode(mode_ == Mode::En ? Mode::Ko : Mode::En);

  if (key.kind == KeyKind::CapsLock) {
    caps_ = !caps_;
    Output o;
    o.preedit = ime_.composing();
    return o;
  }

  // ── 글자 ──
  if (key.kind == KeyKind::Char) {
    if (shortcutHeld) {
      Output o = flush();
      o.cmd = Command::Shortcut;
      o.shortcut = mapUsage(k.usage, false).ch;
      o.modifiers = mods;
      return o;
    }
    Output o;
    if (mode_ == Mode::Ko) {
      // 한글 모드: Caps Lock 은 보지 않는다. 쌍자음은 Shift 로만.
      hangul::Result r = ime_.input(key.ch);
      if (r.handled) {
        addText(o, r.commit);
        o.preedit = r.composing;
        return o;
      }
      addText(o, ime_.flush());
      addText(o, (uint8_t)key.ch);
      return o;
    }
    char c = key.ch;
    if (caps_ && key.letter) c = (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : (char)(c - 'A' + 'a');
    addText(o, (uint8_t)c);
    return o;
  }

  // ── 조합 중 지우기: 자모 하나 ──
  if (key.kind == KeyKind::Backspace && !shortcutHeld && ime_.backspace()) {
    Output o;
    o.preedit = ime_.composing();
    return o;
  }

  // ── 편집 명령: 조합을 먼저 확정한다 ──
  Command cmd = commandOf(key.kind);
  if (cmd != Command::None) {
    Output o = flush();
    o.cmd = cmd;
    o.modifiers = mods;
    return o;
  }

  // ── 쓰지 않는 키(수정 키 · F1 · 한자 등): 조합을 그대로 둔다 ──
  Output o;
  o.preedit = ime_.composing();
  return o;
}

}  // namespace input
