#include "keyin.h"

#include "input/KeyMap.h"

namespace keyin {

Pipeline::Pipeline(Sink sink, void* ctx)
    : sink_(sink), ctx_(ctx), lastPreedit_(0), lastFlags_(memolink::FLAG_KEYBOARD), repeatKey_(0),
      repeatAt_(0), repeatStart_(0) {}

uint8_t Pipeline::flags() const {
  // 이 고리의 꾸러미는 키보드가 X4 에 붙어 있을 때만 나온다
  uint8_t f = memolink::FLAG_KEYBOARD;
  if (im_.mode() == input::Mode::Ko) f |= memolink::FLAG_KO;
  if (im_.capsLock()) f |= memolink::FLAG_CAPS;
  return f;
}

// Stick 의 Pipeline::emit 과 같은 규칙: 바뀐 것이 있을 때만 꾸러미를 낸다
void Pipeline::emit(const input::Output& o) {
  const uint8_t f = flags();
  const bool changed = o.textLen > 0 || o.cmd != input::Command::None || o.modeChanged ||
                       o.preedit != lastPreedit_ || f != lastFlags_;
  if (changed && sink_) {
    memolink::Packet p;
    p.type = memolink::PacketType::Edit;
    p.flags = (uint8_t)(f | (o.modeChanged ? memolink::FLAG_MODE_CHANGED : 0));
    p.cmd = (uint8_t)o.cmd;
    p.shortcut = o.shortcut;
    p.modifiers = o.modifiers;
    p.textLen = (uint8_t)(o.textLen < 4 ? o.textLen : 4);
    for (int i = 0; i < p.textLen; ++i) p.text[i] = o.text[i];
    p.preedit = o.preedit;
    sink_(p, ctx_);
  }
  lastPreedit_ = o.preedit;
  lastFlags_ = f;
}

void Pipeline::report(uint8_t modifiers, const uint8_t keys[6], uint32_t now) {
  input::KeyDown ev[input::ReportDecoder::MAX_EVENTS];
  const int n = dec_.feed(modifiers, keys, ev);
  for (int i = 0; i < n; ++i) {
    emit(im_.key(ev[i]));
    if (input::isRepeatable(ev[i].usage)) {
      repeatKey_ = ev[i].usage;
      repeatStart_ = now;
      repeatAt_ = now + REPEAT_DELAY_MS;
    }
  }
  if (dec_.heldKey() != repeatKey_) repeatKey_ = 0;
}

void Pipeline::commit() { emit(im_.flush()); }

void Pipeline::disconnected() {
  dec_.reset();
  emit(im_.flush());
  repeatKey_ = 0;
}

uint32_t Pipeline::tick(uint32_t now) {
  if (repeatKey_ && now - repeatStart_ > REPEAT_MAX_MS) repeatKey_ = 0;
  if (repeatKey_ && dec_.heldKey() != repeatKey_) repeatKey_ = 0;
  if (!repeatKey_) return NO_WAIT;
  if ((int32_t)(now - repeatAt_) >= 0) {
    input::KeyDown kd = {repeatKey_, dec_.modifiers()};
    emit(im_.key(kd));
    repeatAt_ = now + REPEAT_INTERVAL_MS;
  }
  return repeatAt_ - now;
}

bool Pipeline::ko() const { return im_.mode() == input::Mode::Ko; }
bool Pipeline::caps() const { return im_.capsLock(); }
bool Pipeline::composing() const { return im_.isComposing(); }

}  // namespace keyin
