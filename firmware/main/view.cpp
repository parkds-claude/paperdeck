#include "view.h"

namespace view {

namespace {

const uint32_t ELLIPSIS = 0x2026;
const uint32_t BULLET = 0x2022;
const int HEADER_GAP = 10;  // 제목과 저장 시각 사이
const int STATUS_GAP = 20;  // 상태 막대 왼쪽 글과 오른쪽 조각 사이
const int BATTERY_W = 22;   // 전지 그림 몸통 폭(꼭지 3점은 따로)
const int BATTERY_H = 12;
const int BATTERY_GAP = 6;  // 그림과 글 사이
const int PIECE_GAP = 18;   // 오른쪽 조각 사이
const int BOX_PAD = 6;      // 한/영 상자 안 좌우 여백
const int LINES_X = 40;     // 알림 글의 왼쪽 끝
const int LINES_STEP = 48;  // 알림 줄 사이(줄이 적을 때)
const int LINES_EDGE = 10;  // 알림 글이 화면 끝에 붙지 않게

std::vector<uint32_t> decode(const std::string& s) {
  std::vector<uint32_t> out;
  const char* p = s.c_str();
  while (*p) {
    uint32_t cp;
    p = canvas::nextCodePoint(p, &cp);
    out.push_back(cp);
  }
  return out;
}

int widthOf(const font::BitmapFont& f, const std::vector<uint32_t>& cps) {
  int w = 0;
  for (uint32_t c : cps) w += f.advance(c);
  return w;
}

uint32_t mix(uint32_t h, const char* s) {
  for (const char* p = s; *p; ++p) h = (h ^ (uint8_t)*p) * 16777619u;
  return (h ^ 0xFF) * 16777619u;
}

}  // namespace

int textWidth() { return canvas::W - 2 * MARGIN_X; }

int rows(const font::BitmapFont& body) {
  const int line = body.lineHeight() > 0 ? body.lineHeight() : 37;
  return (BAR_TOP - 2 - TEXT_TOP) / line;
}

std::vector<uint32_t> fit(const font::BitmapFont& f, const std::string& utf8, int room) {
  std::vector<uint32_t> cps = decode(utf8);
  if (widthOf(f, cps) <= room) return cps;
  const int limit = room - f.advance(ELLIPSIS);
  int w = 0;
  size_t keep = 0;
  while (keep < cps.size() && w + f.advance(cps[keep]) <= limit) w += f.advance(cps[keep++]);
  cps.resize(keep);
  cps.push_back(ELLIPSIS);
  return cps;
}

void linesLayout(const font::BitmapFont& f, int count, int* top, int* step) {
  const int cell = f.cellHeight();
  int s = LINES_STEP;
  if (count > 1) {
    const int most = (canvas::H - 2 * LINES_EDGE - cell) / (count - 1);  // 마지막 줄까지 들어가는 줄 사이
    if (most < s) s = most;
  }
  if (s < cell) s = cell;  // 너무 많으면 겹치지 않게 두고, 넘치는 줄은 lines() 가 버린다
  int t = (canvas::H - ((count > 0 ? count - 1 : 0) * s + cell)) / 2;
  if (t < LINES_EDGE) t = LINES_EDGE;
  *top = t;
  *step = s;
}

uint32_t hashHeader(const Status& st) {
  uint32_t h = 2166136261u;
  h = mix(h, st.title);
  return mix(h, st.saved);
}

uint32_t hashStatus(const Status& st) {
  uint32_t h = 2166136261u;
  const char* parts[] = {st.left, st.stick, st.paper, st.lang, st.keyboard};
  for (const char* part : parts) h = mix(h, part);
  h = (h ^ (uint32_t)(st.stickLevel + 1)) * 16777619u;
  h = (h ^ (uint32_t)(st.paperLevel + 1)) * 16777619u;
  return h;
}

int View::glyph(const font::BitmapFont& f, uint32_t cp, int x, int top, bool black) {
  font::Glyph g = f.glyph(cp);
  if (!g.bits) return 0;
  cv_.glyph(g, f.cellHeight(), x, top, black);
  return g.advance;
}

int View::drawText(const font::BitmapFont& f, const std::vector<uint32_t>& cps, int x, int top, bool black) {
  for (uint32_t c : cps) {
    if (x >= canvas::W) break;
    x += glyph(f, c, x, top, black);
  }
  return x;
}

void View::row(int r, const editor::Editor::Row& row) {
  const int y = rowTop(r);
  const int line = lineHeight();
  cv_.fill(0, y, canvas::W, line, false);
  const int top = y + (line - body_.cellHeight()) / 2;
  int x = MARGIN_X + row.indent;
  // 고른 줄(Ctrl+A): 글머리표부터 글 끝까지 검정으로 칠하고 그 위에 흰색으로 그린다(뒤집기)
  const bool ink = !row.selected;
  if (row.selected) {
    const int x0 = x - (row.bullet ? BULLET_SPACE : 0);
    int end = x;
    for (uint32_t cp : row.cps) end += body_.advance(cp);
    if (end > canvas::W) end = canvas::W;
    const int w = row.cps.empty() ? SELECT_EMPTY_W : end - x0;
    cv_.fill(x0, y, w, line, true);
  }
  if (row.bullet) {
    // 글머리표는 글 바로 앞 자리(BULLET_SPACE)의 가운데에 그린다
    const int bx = x - BULLET_SPACE + (BULLET_SPACE - body_.advance(BULLET)) / 2;
    glyph(body_, BULLET, bx, top, ink);
  }
  for (int i = 0; i <= (int)row.cps.size(); ++i) {
    if (i == row.cursorCol) cv_.fill(x - 1, y + 4, 3, line - 8, ink);
    if (i == (int)row.cps.size() || x >= canvas::W) break;
    const uint32_t cp = row.cps[(size_t)i];
    if (i == row.preeditCol) {
      // 조합 중인 글자: 보통 글자 + 밑줄, 커서 막대는 그 뒤(맥의 입력기와 같은 꼴).
      // 2026-12-03: 검정 칸에 흰 글자로 그렸더니 커서가 글자를 덮는 것처럼 보였다(사용자 보고).
      const int adv = body_.advance(cp);
      cv_.fill(x, y + line - 4, adv, 2, ink);
      x += glyph(body_, cp, x, top, ink);
      cv_.fill(x - 1, y + 4, 3, line - 8, ink);
    } else {
      x += glyph(body_, cp, x, top, ink);
    }
  }
}

void View::header(const Status& st) {
  cv_.fill(0, 0, canvas::W, HEADER_H, false);
  cv_.fill(0, HEADER_H - 2, canvas::W, 2, true);
  const int top = (HEADER_H - 2 - small_.cellHeight()) / 2;
  const std::vector<uint32_t> saved = decode(st.saved);
  const int savedW = saved.empty() ? 0 : widthOf(small_, saved);
  const int titleRoom = canvas::W - 2 * MARGIN_X - (savedW ? savedW + HEADER_GAP : 0);
  int x = drawText(small_, fit(small_, st.title, titleRoom), MARGIN_X, top, true);
  if (savedW) {
    x += HEADER_GAP;
    const int right = canvas::W - MARGIN_X - savedW;  // 제목이 짧아도 저장 시각은 제목 바로 뒤
    drawText(small_, saved, x < right ? x : right, top, true);
  }
}

void View::frame(int x, int y, int w, int h) {
  cv_.fill(x, y, w, 1, false);
  cv_.fill(x, y + h - 1, w, 1, false);
  cv_.fill(x, y, 1, h, false);
  cv_.fill(x + w - 1, y, 1, h, false);
}

// 전지 그림(흰 테두리 + 꼭지 + 남은 만큼 채움). level < 0 이면 빈 그림. cy = 가운데 높이
void View::battery(int x, int cy, int level) {
  const int top = cy - BATTERY_H / 2;
  frame(x, top, BATTERY_W, BATTERY_H);
  cv_.fill(x + BATTERY_W, top + 3, 3, BATTERY_H - 6, false);
  if (level < 0) return;
  if (level > 100) level = 100;
  const int inner = BATTERY_W - 4;
  int w = (inner * level + 50) / 100;
  if (level > 0 && w < 2) w = 2;  // 조금이라도 남았으면 보이게
  if (w > 0) cv_.fill(x + 2, top + 2, w, BATTERY_H - 4, false);
}

void View::status(const Status& st) {
  const font::BitmapFont& f = small_;
  const int barH = canvas::H - BAR_TOP;
  cv_.fill(0, BAR_TOP, canvas::W, barH, true);
  const int top = BAR_TOP + (barH - f.cellHeight()) / 2;
  const int cy = BAR_TOP + barH / 2;

  const std::vector<uint32_t> stick = decode(st.stick), paper = decode(st.paper);
  const std::vector<uint32_t> lang = decode(st.lang), kb = decode(st.keyboard);
  const int batteryW = BATTERY_W + 3 + BATTERY_GAP;
  const int langW = lang.empty() ? 0 : widthOf(f, lang) + 2 * BOX_PAD;
  const int kbW = kb.empty() ? 0 : widthOf(f, kb);
  // Stick 칸이 빈 글이면 그림째 뺀다(키보드가 X4 에 바로 붙고 Stick 이 없을 때)
  const int stickW = stick.empty() ? 0 : batteryW + widthOf(f, stick) + PIECE_GAP;
  int total = stickW + batteryW + widthOf(f, paper);
  if (langW) total += PIECE_GAP + langW;
  if (kbW) total += (langW ? 10 : PIECE_GAP) + kbW;
  const int rightX = canvas::W - MARGIN_X - total;

  drawText(f, fit(f, st.left, rightX - STATUS_GAP - MARGIN_X), MARGIN_X, top, false);

  int x = rightX;
  if (stickW) {
    battery(x, cy, st.stickLevel);
    x = drawText(f, stick, x + batteryW, top, false) + PIECE_GAP;
  }
  battery(x, cy, st.paperLevel);
  x = drawText(f, paper, x + batteryW, top, false);
  if (langW) {
    x += PIECE_GAP;
    const int boxH = f.cellHeight() + 4;
    frame(x, cy - boxH / 2, langW, boxH);
    drawText(f, lang, x + BOX_PAD, top, false);
    x += langW;
  }
  if (kbW) {
    x += langW ? 10 : PIECE_GAP;
    drawText(f, kb, x, top, false);
  }
}

void View::lines(const char* const* lines, int count) {
  cv_.clear();
  int top, step;
  linesLayout(body_, count, &top, &step);
  for (int i = 0; i < count; ++i, top += step) {
    if (top + body_.cellHeight() > canvas::H) break;
    if (!lines[i] || !lines[i][0]) continue;
    cv_.text(body_, lines[i], LINES_X, top, true, canvas::W - LINES_EDGE);
  }
}

void View::off(const char* caption, const uint8_t* art, size_t artLen) {
  cv_.clear();
  const int stride = canvas::W / 8;
  if (art && artLen == (size_t)stride * canvas::H) {
    // 검정 점이 이어진 만큼씩 채운다(그림판이 뒤집기를 맡는다)
    for (int y = 0; y < canvas::H; ++y) {
      const uint8_t* line = art + y * stride;
      int x = 0;
      while (x < canvas::W) {
        if (!(line[x / 8] & (0x80 >> (x % 8)))) {
          ++x;
          continue;
        }
        const int from = x;
        while (x < canvas::W && (line[x / 8] & (0x80 >> (x % 8)))) ++x;
        cv_.fill(from, y, x - from, 1, true);
      }
    }
  } else {
    const char* name = "종이덱";
    const int w = canvas::textWidth(body_, name);
    cv_.text(body_, name, (canvas::W - w) / 2, (BAR_TOP - body_.cellHeight()) / 2, true);
  }
  const int barH = canvas::H - BAR_TOP;
  cv_.fill(0, BAR_TOP, canvas::W, barH, true);
  if (caption && caption[0]) {
    const std::vector<uint32_t> cps = fit(small_, caption, canvas::W - 2 * MARGIN_X);
    const int cw = widthOf(small_, cps);
    drawText(small_, cps, (canvas::W - cw) / 2, BAR_TOP + (barH - small_.cellHeight()) / 2, false);
  }
}

void View::page(const Status& st, const std::vector<editor::Editor::Row>& rows) {
  cv_.clear();
  header(st);
  const int n = view::rows(body_);
  for (size_t r = 0; r < rows.size() && (int)r < n; ++r) row((int)r, rows[r]);
  status(st);
}

}  // namespace view
