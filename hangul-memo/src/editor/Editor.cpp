#include "editor/Editor.h"

#include <algorithm>

#include "editor/Utf8.h"
#include "input/InputMethod.h"
#include "input/KeyMap.h"

namespace editor {

using input::Command;

namespace {

bool isCtrl(uint8_t mods) {
  return (mods & (input::MOD_LCTRL | input::MOD_RCTRL | input::MOD_LGUI | input::MOD_RGUI)) != 0;
}

bool isShift(uint8_t mods) { return (mods & (input::MOD_LSHIFT | input::MOD_RSHIFT)) != 0; }

}  // namespace

Editor::Editor(const Metrics& m, int width, int rows, size_t maxChars, Indent indent)
    : m_(m), width_(width > 1 ? width : 1), rows_(rows > 1 ? rows : 1), maxChars_(maxChars),
      indent_(indent), cursor_(0), preedit_(0), affinityEnd_(false), stickyX_(-1), top_(0), modified_(false),
      allSelected_(false) {
  relayout();
}

bool Editor::load(const std::string& utf8) {
  // 한 글자씩 해독해 한도까지만 담는다. 통째로 해독하면 파일 바이트 수 × 4바이트가 더 든다
  // (X4 는 PSRAM 이 없어 8천 자 메모를 열다 메모리가 모자랐다, 2026-12-03).
  allSelected_ = false;
  text_.clear();
  text_.reserve(utf8.size() < maxChars_ ? utf8.size() : maxChars_);
  bool whole = true;
  bool title = true;   // 첫 문단
  bool atLead = true;  // 문단 앞(단계 탭이 올 수 있는 자리)
  int lead = 0;
  Utf8Reader in(utf8);
  while (!in.done()) {
    if (text_.size() >= maxChars_) {
      whole = false;
      break;
    }
    uint32_t c = in.next();
    if (c == '\r') {
      if (in.peekByte() == '\n') continue;  // CRLF → LF
      c = '\n';
    }
    if (c == '\t') {
      if (!title && atLead && lead < MAX_LEVEL) {  // 단계 탭
        text_.push_back('\t');
        ++lead;
        continue;
      }
      atLead = false;
      for (int k = 0; k < TAB_SPACES; ++k) {
        if (text_.size() >= maxChars_) {
          whole = false;
          break;
        }
        text_.push_back(' ');
      }
      continue;
    }
    if (c < 0x20 && c != '\n') continue;
    text_.push_back(c);
    if (c == '\n') {
      title = false;
      atLead = true;
      lead = 0;
    } else {
      atLead = false;
    }
  }
  cursor_ = text_.size();
  preedit_ = 0;
  affinityEnd_ = false;
  stickyX_ = -1;
  top_ = 0;
  modified_ = false;
  relayout();
  ensureVisible();
  return whole;
}

std::string Editor::utf8() const { return encodeUtf8(text_); }

std::string Editor::title(size_t limit) const {
  std::string out;
  for (size_t i = 0; i < text_.size() && i < limit && text_[i] != '\n'; ++i) appendUtf8(out, text_[i]);
  return out;
}

uint32_t Editor::viewAt(size_t i) const {
  if (!preedit_) return text_[i];
  if (i < cursor_) return text_[i];
  if (i == cursor_) return preedit_;
  return text_[i - 1];
}

void Editor::insert(const uint32_t* cps, int n) {
  for (int i = 0; i < n; ++i) {
    uint32_t c = cps[i];
    if (c < 0x20 && c != '\n') continue;
    if (c == 0x7F) continue;
    if (text_.size() >= maxChars_) break;
    text_.insert(text_.begin() + (long)cursor_, c);
    ++cursor_;
    modified_ = true;
  }
}

void Editor::setCursor(size_t c) {
  cursor_ = c > text_.size() ? text_.size() : c;
  affinityEnd_ = false;
}

Editor::Action Editor::apply(const uint32_t* text, int textLen, uint8_t cmdValue, char shortcut,
                             uint8_t mods, uint32_t preedit) {
  Action action = Action::None;
  // 명령은 조합 글자 없이 처리한다(InputMethod 가 먼저 확정한다).
  // 줄 나누기는 글 길이에 비례해 비싸다. 줄 정보가 필요한 명령 앞에서만 새로 하고, 끝에서 한 번 한다.
  bool layoutValid = preedit_ == 0;
  preedit_ = 0;
  // 전체 고르기는 바로 다음 편집 하나에만 산다(아래 Ctrl+A 가 다시 고른다)
  const bool wasAll = allSelected_ && !(text && textLen > 0) && preedit == 0;
  allSelected_ = false;

  if (text && textLen > 0) {
    insert(text, textLen);
    affinityEnd_ = false;
    stickyX_ = -1;
    layoutValid = false;
  }

  Command cmd = (Command)cmdValue;
  if (wasAll && (cmd == Command::Backspace || cmd == Command::Delete)) {
    // 고른 채 지우기: 글을 모두 지운다
    text_.clear();
    cursor_ = 0;
    top_ = 0;
    affinityEnd_ = false;
    stickyX_ = -1;
    modified_ = true;
    cmd = Command::None;
    layoutValid = false;
  }
  const bool needsLines = cmd == Command::Up || cmd == Command::Down || cmd == Command::Home ||
                          cmd == Command::End || cmd == Command::PageUp || cmd == Command::PageDown;
  const bool ctrl = isCtrl(mods);
  // Ctrl+Shift+위 · 아래: 커서가 아니라 항목을 옮긴다
  const bool moving = ctrl && isShift(mods) && (cmd == Command::Up || cmd == Command::Down);
  if (needsLines && !moving && !layoutValid) relayout();
  bool vertical = false;
  switch (cmd) {
    case Command::Backspace:
      backspace();
      affinityEnd_ = false;
      break;
    case Command::Delete:
      del();
      affinityEnd_ = false;
      break;
    case Command::Enter:
      enter();
      affinityEnd_ = false;
      break;
    case Command::Tab:
      shiftLevel(isShift(mods) ? -1 : 1);
      affinityEnd_ = false;
      break;
    case Command::Left: {
      // 글 맨 앞에서는 단계 탭을 건너 위 문단 끝으로 간다
      const size_t ps = paraStart(cursor_);
      if (cursor_ > ps + (size_t)levelAt(ps)) {
        setCursor(cursor_ - 1);
      } else if (ps > 0) {
        setCursor(ps - 1);
      }
      break;
    }
    case Command::Right:
      if (cursor_ < text_.size()) {
        if (text_[cursor_] == '\n') {
          setCursor(cursor_ + 1 + (size_t)levelAt(cursor_ + 1));  // 아래 문단의 글 맨 앞
        } else {
          setCursor(cursor_ + 1);
        }
      }
      break;
    case Command::Up:
      if (moving) {
        moveItem(-1);
      } else {
        moveVertical(-1);
        vertical = true;
      }
      break;
    case Command::Down:
      if (moving) {
        moveItem(1);
      } else {
        moveVertical(1);
        vertical = true;
      }
      break;
    case Command::Home:
      if (ctrl) {
        setCursor(0);
      } else {
        const Line& l = lines_[(size_t)cursorLine()];
        setCursor(l.start);
      }
      break;
    case Command::End:
      if (ctrl) {
        setCursor(text_.size());
      } else {
        int li = cursorLine();
        const Line& l = lines_[(size_t)li];
        setCursor(l.end);
        affinityEnd_ = l.wrapped;
      }
      break;
    case Command::PageUp:
      if (ctrl) {
        action = Action::PrevFile;
      } else {
        moveVertical(-(rows_ - 1 > 0 ? rows_ - 1 : 1));
        vertical = true;
      }
      break;
    case Command::PageDown:
      if (ctrl) {
        action = Action::NextFile;
      } else {
        moveVertical(rows_ - 1 > 0 ? rows_ - 1 : 1);
        vertical = true;
      }
      break;
    case Command::Shortcut:
      if (ctrl) {
        char c = shortcut;
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        if (c == 's') action = Action::Save;
        if (c == 'n') action = Action::NewFile;
        if (c == '1') action = Action::InsertDate;
        if (c == 'a') allSelected_ = !text_.empty();
      }
      break;
    default:
      break;
  }
  if (!vertical && cmd != Command::None) stickyX_ = -1;

  preedit_ = preedit;
  relayout();
  ensureVisible();
  return action;
}

int Editor::indentOf(int level, bool item) const {
  return item ? level * indent_.step + indent_.bullet : 0;
}

// 문단마다: 단계 탭을 세고(줄에는 넣지 않는다), 남은 폭(글 칸 − 들여쓰기)에 맞춰 줄로 나눈다.
void Editor::relayout() {
  lines_.clear();
  const size_t n = viewSize();
  size_t i = 0;
  bool item = false;  // 첫 문단은 제목
  for (;;) {
    int level = 0;
    if (item) {
      while (i < n && viewAt(i) == '\t') {
        ++level;
        ++i;
      }
    }
    const int indent = indentOf(level, item);
    int avail = width_ - indent;
    if (avail < 1) avail = 1;
    size_t start = i;
    int x = 0;
    size_t lastBreak = 0;  // 마지막 빈칸 다음 자리(0 = 없음)
    bool firstLine = true;
    for (; i < n; ++i) {
      uint32_t c = viewAt(i);
      if (c == '\n') break;
      int w = m_.advance(c);
      if (c != ' ' && x + w > avail && i > start) {
        size_t cut = (lastBreak > start) ? lastBreak : i;
        Line l = {start, cut, true, indent, item && firstLine};
        lines_.push_back(l);
        firstLine = false;
        start = cut;
        lastBreak = 0;
        x = 0;
        for (size_t k = start; k < i; ++k) x += m_.advance(viewAt(k));
      }
      x += w;
      if (c == ' ') lastBreak = i + 1;
    }
    Line last = {start, i, false, indent, item && firstLine};
    lines_.push_back(last);
    if (i >= n) break;
    ++i;  // 줄바꿈
    item = true;
  }
}

// ── 문단 · 단계 ──

size_t Editor::paraStart(size_t pos) const {
  if (pos > text_.size()) pos = text_.size();
  while (pos > 0 && text_[pos - 1] != '\n') --pos;
  return pos;
}

size_t Editor::paraEnd(size_t pos) const {
  while (pos < text_.size() && text_[pos] != '\n') ++pos;
  return pos;
}

int Editor::levelAt(size_t ps) const {
  if (ps == 0) return 0;  // 제목
  int level = 0;
  while (ps + (size_t)level < text_.size() && text_[ps + (size_t)level] == '\t') ++level;
  return level;
}

// 새 문단을 연다. 단계는 지금 문단과 같다(제목에서는 0).
// 자식이 있는 항목의 끝에서는 첫 자식 자리에 연다: 같은 단계로 열면 자식들이 새 항목에 딸려 버린다.
void Editor::enter() {
  const size_t ps = paraStart(cursor_);
  const int level = levelAt(ps);
  int newLevel = level;
  const size_t pe = paraEnd(cursor_);
  if (ps != 0 && cursor_ == pe && pe < text_.size() && levelAt(pe + 1) > level) newLevel = level + 1;
  if (newLevel > MAX_LEVEL) newLevel = MAX_LEVEL;
  if (text_.size() + 1 + (size_t)newLevel > maxChars_) return;
  text_.insert(text_.begin() + (long)cursor_, (size_t)newLevel + 1, (uint32_t)'\t');
  text_[cursor_] = '\n';
  cursor_ += 1 + (size_t)newLevel;
  modified_ = true;
}

// 글 맨 앞에서는 위 문단에 붙인다(줄바꿈과 단계 탭을 지운다). 제목 맨 앞에서는 아무것도 안 한다.
void Editor::backspace() {
  const size_t ps = paraStart(cursor_);
  const size_t ts = ps + (size_t)levelAt(ps);
  if (cursor_ > ts) {
    text_.erase(text_.begin() + (long)(cursor_ - 1));
    --cursor_;
    modified_ = true;
  } else if (ps > 0) {
    text_.erase(text_.begin() + (long)(ps - 1), text_.begin() + (long)ts);
    cursor_ = ps - 1;
    modified_ = true;
  }
}

// 문단 끝에서는 아래 문단을 붙인다(줄바꿈과 그 문단의 단계 탭을 지운다).
void Editor::del() {
  if (cursor_ >= text_.size()) return;
  size_t n = 1;
  if (text_[cursor_] == '\n') n += (size_t)levelAt(cursor_ + 1);
  text_.erase(text_.begin() + (long)cursor_, text_.begin() + (long)(cursor_ + n));
  modified_ = true;
}

void Editor::split(std::vector<Para>* out, size_t* para, size_t* offset) const {
  out->clear();
  *para = 0;
  *offset = 0;
  size_t i = 0;
  for (;;) {
    Para p;
    p.level = 0;
    if (!out->empty()) {
      while (i < text_.size() && text_[i] == '\t') {
        ++p.level;
        ++i;
      }
    }
    const size_t ts = i;
    while (i < text_.size() && text_[i] != '\n') ++i;
    p.body.assign(text_.begin() + (long)ts, text_.begin() + (long)i);
    if (cursor_ >= ts && cursor_ <= i) {
      *para = out->size();
      *offset = cursor_ - ts;
    }
    out->push_back(p);
    if (i >= text_.size()) break;
    ++i;
  }
}

void Editor::join(const std::vector<Para>& ps, size_t para, size_t offset) {
  text_.clear();
  for (size_t k = 0; k < ps.size(); ++k) {
    if (k > 0) {
      text_.push_back('\n');
      text_.insert(text_.end(), (size_t)ps[k].level, (uint32_t)'\t');
    }
    if (k == para) cursor_ = text_.size() + offset;
    text_.insert(text_.end(), ps[k].body.begin(), ps[k].body.end());
  }
  modified_ = true;
}

bool Editor::shiftLevel(int delta) {
  std::vector<Para> ps;
  size_t cp, off;
  split(&ps, &cp, &off);
  if (cp == 0) return false;  // 제목
  const int level = ps[cp].level;
  size_t end = cp + 1;  // 딸린 항목의 끝
  int deepest = level;
  while (end < ps.size() && ps[end].level > level) {
    if (ps[end].level > deepest) deepest = ps[end].level;
    ++end;
  }
  if (delta > 0) {
    // 위 항목의 자식까지만 될 수 있다. 첫 항목은 위에 항목이 없다.
    if (cp < 2 || ps[cp - 1].level < level) return false;
    if (deepest + 1 > MAX_LEVEL) return false;
    if (text_.size() + (end - cp) > maxChars_) return false;
    for (size_t k = cp; k < end; ++k) ++ps[k].level;
    join(ps, cp, off);
    return true;
  }
  if (level == 0) return false;
  // 원래 부모의 남은 자식(과 그 딸린 항목)은 부모에 남기고, 그 뒤로 옮긴다
  size_t after = end;
  while (after < ps.size() && ps[after].level >= level) ++after;
  for (size_t k = cp; k < end; ++k) --ps[k].level;
  std::rotate(ps.begin() + (long)cp, ps.begin() + (long)end, ps.begin() + (long)after);
  join(ps, cp + (after - end), off);
  return true;
}

bool Editor::moveItem(int delta) {
  std::vector<Para> ps;
  size_t cp, off;
  split(&ps, &cp, &off);
  if (cp == 0) return false;  // 제목
  const int level = ps[cp].level;
  size_t end = cp + 1;
  while (end < ps.size() && ps[end].level > level) ++end;
  if (delta < 0) {
    size_t q = cp - 1;  // 앞 항목(같은 단계)을 찾는다. 더 얕은 항목(부모)이나 제목을 만나면 없다
    while (q >= 1 && ps[q].level > level) --q;
    if (q < 1 || ps[q].level != level) return false;
    std::rotate(ps.begin() + (long)q, ps.begin() + (long)cp, ps.begin() + (long)end);
    join(ps, q, off);
    return true;
  }
  if (end >= ps.size() || ps[end].level != level) return false;
  size_t end2 = end + 1;
  while (end2 < ps.size() && ps[end2].level > level) ++end2;
  std::rotate(ps.begin() + (long)cp, ps.begin() + (long)end, ps.begin() + (long)end2);
  join(ps, cp + (end2 - end), off);
  return true;
}

int Editor::lineOf(size_t v, bool affinityEnd) const {
  // v 를 담은 줄. 끊긴 줄의 끝(= 다음 줄 처음)은 다음 줄로 본다(끝에 붙었으면 그 줄).
  int lo = 0, hi = (int)lines_.size() - 1, found = hi;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    if (lines_[(size_t)mid].start <= v) {
      found = mid;
      lo = mid + 1;
    } else {
      hi = mid - 1;
    }
  }
  if (affinityEnd && found > 0) {
    const Line& prev = lines_[(size_t)found - 1];
    if (prev.wrapped && prev.end == v) return found - 1;
  }
  return found;
}

int Editor::cursorLine() const { return lineOf(viewCursor(), affinityEnd_ && !preedit_); }

int Editor::xOf(const Line& l, size_t v) const {
  int x = 0;
  for (size_t k = l.start; k < v && k < l.end; ++k) x += m_.advance(viewAt(k));
  return x;
}

size_t Editor::indexAtX(int line, int x) const {
  const Line& l = lines_[(size_t)line];
  // 끊긴 줄의 끝 자리는 다음 줄 처음과 같으므로 고르지 않는다
  size_t last = l.wrapped && l.end > l.start ? l.end - 1 : l.end;
  size_t best = l.start;
  int bestDist = x;  // start 의 x 는 0
  int cx = 0;
  for (size_t k = l.start; k < last; ++k) {
    cx += m_.advance(viewAt(k));
    int d = cx > x ? cx - x : x - cx;
    if (d < bestDist) {
      bestDist = d;
      best = k + 1;
    }
  }
  return best;
}

void Editor::moveVertical(int delta) {
  int li = cursorLine();
  const Line& cur = lines_[(size_t)li];
  // 가로 자리는 화면 기준이다(들여쓰기 포함). 단계가 다른 줄로 가도 같은 자리에 선다
  if (stickyX_ < 0) stickyX_ = cur.indent + xOf(cur, cursor_);
  int target = li + delta;
  if (target < 0) {
    setCursor(0);
    stickyX_ = -1;  // 맨 앞으로 갔으니 가로 자리도 새로 잡는다
    return;
  }
  if (target >= (int)lines_.size()) {
    setCursor(text_.size());
    stickyX_ = -1;
    return;
  }
  const Line& t = lines_[(size_t)target];
  size_t idx = indexAtX(target, stickyX_ > t.indent ? stickyX_ - t.indent : 0);
  cursor_ = idx;
  affinityEnd_ = t.wrapped && idx == t.end;
}

void Editor::ensureVisible() {
  int maxTop = (int)lines_.size() - 1;
  if (top_ > maxTop) top_ = maxTop;
  if (top_ < 0) top_ = 0;
  int cl = cursorLine();
  if (cl < top_) top_ = cl;
  if (cl >= top_ + rows_) top_ = cl - rows_ + 1;
  // 글이 줄어 아래가 비면 위쪽을 당긴다
  int lastTop = (int)lines_.size() - rows_;
  if (lastTop < 0) lastTop = 0;
  if (top_ > lastTop) top_ = lastTop;
}

Editor::Row Editor::row(int r) const {
  Row out;
  out.preeditCol = -1;
  out.cursorCol = -1;
  out.indent = 0;
  out.bullet = false;
  int li = top_ + r;
  if (r < 0 || r >= rows_ || li >= (int)lines_.size()) return out;
  const Line& l = lines_[(size_t)li];
  out.indent = l.indent;
  out.bullet = l.bullet;
  out.selected = allSelected_;
  out.cps.reserve(l.end - l.start);
  for (size_t k = l.start; k < l.end; ++k) out.cps.push_back(viewAt(k));
  if (preedit_) {
    if (cursor_ >= l.start && cursor_ < l.end) out.preeditCol = (int)(cursor_ - l.start);
  } else if (cursorLine() == li) {
    out.cursorCol = (int)(cursor_ - l.start);
  }
  return out;
}

uint32_t Editor::rowSignature(int r) const {
  if (r < 0 || r >= rows_) return 0;
  Row row = this->row(r);
  uint32_t h = 2166136261u;  // FNV-1a
  for (uint32_t c : row.cps) {
    h = (h ^ c) * 16777619u;
  }
  h = (h ^ (uint32_t)(row.preeditCol + 2)) * 16777619u;
  h = (h ^ (uint32_t)(row.cursorCol + 2) << 8) * 16777619u;
  h = (h ^ (uint32_t)(row.indent * 4 + (row.bullet ? 1 : 0) + (row.selected ? 2 : 0))) * 16777619u;
  return h ? h : 1;
}

}  // namespace editor
