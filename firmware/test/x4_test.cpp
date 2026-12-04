// x4-memo 맥 시험: 단추 사다리 · 전지 셈 · 그림판(돌리기, 채우기, 글자) · UTF-8 읽기.
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "book.h"
#include "canvas.h"
#include "hidmap.h"
#include "hotkey.h"
#include "keyin.h"
#include "ladder.h"
#include "view.h"
#include "wave.h"

static int g_pass = 0, g_fail = 0;
#define CHECK(c)                                                  \
  do {                                                            \
    if (c) {                                                      \
      ++g_pass;                                                   \
    } else {                                                      \
      ++g_fail;                                                   \
      printf("  실패 %s:%d  %s\n", __FILE__, __LINE__, #c);       \
    }                                                             \
  } while (0)

using board::Button;

static void ladderTests() {
  // SUMI 가 세 대에서 잰 값은 모두 맞는 단추로 가야 한다.
  int back[] = {3597, 3470, 3470}, conf[] = {2760, 2666, 2655}, left[] = {1530, 1480, 1470}, right[] = {6, 6, 3};
  for (int v : back) CHECK(board::buttonFromAdc1(v) == Button::Back);
  for (int v : conf) CHECK(board::buttonFromAdc1(v) == Button::Confirm);
  for (int v : left) CHECK(board::buttonFromAdc1(v) == Button::Left);
  for (int v : right) CHECK(board::buttonFromAdc1(v) == Button::Right);
  int up[] = {2300, 2222, 2205}, down[] = {6, 5, 3};
  for (int v : up) CHECK(board::buttonFromAdc2(v) == Button::Up);
  for (int v : down) CHECK(board::buttonFromAdc2(v) == Button::Down);
  // 안 누름(3800 넘음)과 못 읽음(-1)
  CHECK(board::buttonFromAdc1(4095) == Button::None);
  CHECK(board::buttonFromAdc1(3801) == Button::None);
  CHECK(board::buttonFromAdc1(-1) == Button::None);
  CHECK(board::buttonFromAdc2(4095) == Button::None);
  CHECK(board::buttonFromAdc2(-1) == Button::None);
  // 경계 바로 위 · 아래
  CHECK(board::buttonFromAdc1(3101) == Button::Back);
  CHECK(board::buttonFromAdc1(3100) == Button::Confirm);
  CHECK(board::buttonFromAdc1(2090) == Button::Left);
  CHECK(board::buttonFromAdc1(750) == Button::Right);
  CHECK(board::buttonFromAdc2(1121) == Button::Up);
  CHECK(board::buttonFromAdc2(1120) == Button::Down);
}


// 단추 떨림 거르기: 10ms 마다 읽은 값 → 눌림 · 뗌 · 길게.
static int feedRun(board::Debouncer& d, board::Button b, uint32_t from, uint32_t to, std::vector<board::Edge>& got) {
  int n = 0;
  for (uint32_t t = from; t <= to; t += 10) {
    board::Edge out[3];
    int k = d.feed(b, t, out);
    for (int i = 0; i < k; ++i) got.push_back(out[i]);
    n += k;
  }
  return n;
}

static void debounceTests() {
  using board::Button;
  using board::Kind;
  {
    board::Debouncer d;
    std::vector<board::Edge> got;
    feedRun(d, Button::None, 0, 50, got);
    CHECK(got.empty());
    feedRun(d, Button::Confirm, 60, 70, got);  // 두 번 같아야 믿는다
    CHECK(got.size() == 1 && got[0].button == Button::Confirm && got[0].kind == Kind::Press);
    feedRun(d, Button::Confirm, 80, 2100, got);
    CHECK(got.size() == 2 && got[1].kind == Kind::Long && got[1].heldMs >= board::LONG_MS);
    feedRun(d, Button::Confirm, 2110, 3000, got);
    CHECK(got.size() == 2);  // 길게는 한 번만
    feedRun(d, Button::None, 3010, 3020, got);
    CHECK(got.size() == 3 && got[2].kind == Kind::Release && got[2].heldMs == 3020 - 70);
  }
  {
    // 한 번만 튄 값은 버린다
    board::Debouncer d;
    std::vector<board::Edge> got;
    feedRun(d, Button::None, 0, 30, got);
    feedRun(d, Button::Left, 40, 40, got);
    feedRun(d, Button::None, 50, 100, got);
    CHECK(got.empty());
  }
  {
    // 단추를 바로 바꾸면 뗌과 눌림이 함께 나온다
    board::Debouncer d;
    std::vector<board::Edge> got;
    feedRun(d, Button::None, 0, 20, got);
    feedRun(d, Button::Left, 30, 100, got);
    got.clear();
    feedRun(d, Button::Right, 110, 120, got);
    CHECK(got.size() == 2 && got[0].button == Button::Left && got[0].kind == Kind::Release &&
          got[1].button == Button::Right && got[1].kind == Kind::Press);
  }
  {
    // 켤 때 이미 눌려 있던 단추(전원 단추로 깨운 손)는 뗄 때까지 아무 일도 내지 않는다.
    // 안 그러면 깨우자마자 뗌을 받아 다시 잔다.
    board::Debouncer d;
    std::vector<board::Edge> got;
    feedRun(d, Button::Power, 0, 3000, got);
    CHECK(got.empty());
    feedRun(d, Button::None, 3010, 3100, got);
    CHECK(got.empty());
    feedRun(d, Button::Power, 3110, 3200, got);
    CHECK(got.size() == 1 && got[0].button == Button::Power && got[0].kind == Kind::Press);
    feedRun(d, Button::None, 3210, 3220, got);
    CHECK(got.size() == 2 && got[1].kind == Kind::Release);
  }
}

static void batteryTests() {
  CHECK(board::percentFromMv(4200) == 100);
  CHECK(board::percentFromMv(3000) == 0);
  int a = board::percentFromMv(3700), b = board::percentFromMv(3900);
  CHECK(a > 0 && a < 100);
  CHECK(b > a);  // 전압이 높으면 더 차 있다
  int prev = -1;
  bool mono = true;
  for (int mv = 3300; mv <= 4200; mv += 10) {
    int p = board::percentFromMv(mv);
    if (p < prev) mono = false;
    prev = p;
  }
  CHECK(mono);
}

static void canvasTests() {
  std::vector<uint8_t> buf(canvas::BYTES);
  canvas::Canvas c(buf.data(), false);
  c.clear();
  CHECK(buf[0] == 0xFF && buf[canvas::BYTES - 1] == 0xFF);
  c.pixel(0, 0, true);
  CHECK(buf[0] == 0x7F);  // 왼쪽 비트가 MSB, 0 = 검정
  CHECK(c.isBlack(0, 0));
  c.pixel(0, 0, false);
  CHECK(buf[0] == 0xFF);
  c.pixel(-1, 0, true);
  c.pixel(800, 479, true);  // 화면 밖은 무시
  CHECK(buf[0] == 0xFF);

  // 바이트에 맞지 않는 네모: x 3..12(10점), 줄 2..3
  c.fill(3, 2, 10, 2, true);
  for (int x = 0; x < 20; ++x) CHECK(c.isBlack(x, 2) == (x >= 3 && x < 13));
  CHECK(!c.isBlack(5, 1) && !c.isBlack(5, 4));
  // 화면 밖으로 넘치는 네모는 잘린다
  c.clear();
  c.fill(790, 470, 50, 50, true);
  CHECK(c.isBlack(799, 479) && c.isBlack(790, 470) && !c.isBlack(789, 470));
  c.fill(-5, -5, 10, 10, true);
  CHECK(c.isBlack(0, 0) && c.isBlack(4, 4) && !c.isBlack(5, 5));

  // 돌림: 논리 (0,0) 은 패널 (799,479)
  std::vector<uint8_t> fb(canvas::BYTES);
  canvas::Canvas f(fb.data(), true);
  f.clear();
  f.pixel(0, 0, true);
  CHECK(fb[canvas::BYTES - 1] == 0xFE);
  CHECK(f.isBlack(0, 0));
  f.clear();
  f.fill(0, 0, 8, 1, true);  // 논리 첫 줄 앞 8점 → 패널 마지막 줄 끝 바이트
  CHECK(fb[canvas::BYTES - 1] == 0x00 && fb[canvas::BYTES - 2] == 0xFF);
  int py, ph;
  f.panelRows(0, 40, &py, &ph);
  CHECK(py == 440 && ph == 40);
  f.panelRows(470, 20, &py, &ph);  // 넘치면 자른다
  CHECK(py == 0 && ph == 10);
  c.panelRows(100, 37, &py, &ph);
  CHECK(py == 100 && ph == 37);
}

static void utf8Tests() {
  uint32_t cp;
  const char* s = "A가\xF0\x9F\x98\x80";
  const char* p = canvas::nextCodePoint(s, &cp);
  CHECK(cp == 'A' && p == s + 1);
  p = canvas::nextCodePoint(p, &cp);
  CHECK(cp == 0xAC00 && p == s + 4);
  p = canvas::nextCodePoint(p, &cp);
  CHECK(cp == 0x1F600 && *p == 0);
  const char bad[] = {(char)0xEA, 'B', 0};  // 끊긴 3바이트 글자
  p = canvas::nextCodePoint(bad, &cp);
  CHECK(cp == 0xFFFD && *p == 'B');
  const char cut[] = {(char)0xEA, (char)0xB0, 0};  // 끝에서 끊김: 0 을 넘어 읽지 않는다
  p = canvas::nextCodePoint(cut, &cp);
  CHECK(cp == 0xFFFD && p <= cut + 2);
}

static void fontTests(const char* fontPath) {
  std::ifstream in(fontPath, std::ios::binary);
  if (!in) {
    printf("  글꼴 %s 없음, 글자 시험 건너뜀\n", fontPath);
    return;
  }
  std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  font::BitmapFont f;
  CHECK(f.load(data.data(), data.size()));
  std::vector<uint8_t> buf(canvas::BYTES);
  canvas::Canvas c(buf.data(), false);
  c.clear();
  int end = c.text(f, "한글 Hangul", 10, 10, true);
  CHECK(end == 10 + canvas::textWidth(f, "한글 Hangul"));
  int black = 0;
  for (int y = 10; y < 10 + f.cellHeight(); ++y)
    for (int x = 10; x < end; ++x) black += c.isBlack(x, y);
  CHECK(black > 100);  // 무언가 그려졌다
  // maxX 를 넘는 글자는 그리지 않는다
  int stop = c.text(f, "가나다라마바사", 0, 100, true, 60);
  CHECK(stop <= 60);
  // 흰 글자(검정 막대 위)
  c.fill(0, 200, 800, 41, true);
  c.text(f, "가", 10, 203, false);
  int white = 0;
  for (int y = 203; y < 203 + f.cellHeight(); ++y)
    for (int x = 10; x < 10 + f.advance(0xAC00); ++x) white += !c.isBlack(x, y);
  CHECK(white > 20);
}


static bool readFont(const char* path, std::vector<uint8_t>& data, font::BitmapFont& f) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  data.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  return f.load(data.data(), data.size());
}

static int blackIn(const canvas::Canvas& c, int x0, int y0, int x1, int y1) {
  int n = 0;
  for (int y = y0; y < y1; ++y)
    for (int x = x0; x < x1; ++x) n += c.isBlack(x, y);
  return n;
}

static editor::Editor::Row rowOf(const char* utf8, int cursorCol, int preeditCol, int indent, bool bullet) {
  editor::Editor::Row r;
  const char* p = utf8;
  while (*p) {
    uint32_t cp;
    p = canvas::nextCodePoint(p, &cp);
    r.cps.push_back(cp);
  }
  r.cursorCol = cursorCol;
  r.preeditCol = preeditCol;
  r.indent = indent;
  r.bullet = bullet;
  return r;
}

static view::Status statusOf(const char* left, const char* title, const char* saved) {
  view::Status st;
  memset(&st, 0, sizeof(st));
  snprintf(st.left, sizeof(st.left), "%s", left);
  snprintf(st.title, sizeof(st.title), "%s", title);
  snprintf(st.saved, sizeof(st.saved), "%s", saved);
  snprintf(st.stick, sizeof(st.stick), "Stick 80%%");
  snprintf(st.paper, sizeof(st.paper), "X4 95%%");
  snprintf(st.lang, sizeof(st.lang), "한");
  snprintf(st.keyboard, sizeof(st.keyboard), "키보드");
  st.stickLevel = 80;
  st.paperLevel = 95;
  return st;
}

static void viewTests(const char* bodyPath, const char* smallPath) {
  std::vector<uint8_t> bodyData, smallData;
  font::BitmapFont body, small;
  if (!readFont(bodyPath, bodyData, body) || !readFont(smallPath, smallData, small)) {
    printf("  글꼴 없음, 화면 배치 시험 건너뜀\n");
    ++g_fail;
    return;
  }
  std::vector<uint8_t> buf(canvas::BYTES);
  canvas::Canvas c(buf.data(), false);
  view::View v(c, body, small);
  const int line = body.lineHeight();

  // 배치: 26px 글꼴(줄 37)로 11줄, 글 줄은 상태 막대에 닿지 않는다
  CHECK(view::rows(body) == 11);
  CHECK(view::textWidth() == 780);
  CHECK(v.rowTop(0) == view::TEXT_TOP);
  CHECK(v.rowTop(10) + line <= view::BAR_TOP - 2);
  CHECK(v.rowTop(0) >= view::HEADER_H);

  // 맞추기: 짧으면 그대로, 길면 "…" 로 끝나고 폭 안
  CHECK(view::fit(small, "가나", 500).size() == 2);
  std::vector<uint32_t> cut = view::fit(small, "가나다라마바사아자차카타파하", 100);
  int w = 0;
  for (uint32_t cp : cut) w += small.advance(cp);
  CHECK(!cut.empty() && cut.back() == 0x2026 && w <= 100);
  CHECK(view::fit(small, "", 100).empty());

  // 글 줄: 줄 칸만 지우고 그린다(이웃 줄은 그대로)
  c.fill(0, 0, canvas::W, canvas::H, true);
  v.row(1, rowOf("", -1, -1, 0, false));
  CHECK(blackIn(c, 0, v.rowTop(1), canvas::W, v.rowTop(1) + line) == 0);
  CHECK(c.isBlack(5, v.rowTop(1) - 1) && c.isBlack(5, v.rowTop(2)));

  // 글자 · 커서
  c.clear();
  const int adv = body.advance(0xAC00);
  v.row(0, rowOf("가", -1, -1, 0, false));
  CHECK(blackIn(c, view::MARGIN_X, v.rowTop(0), view::MARGIN_X + adv, v.rowTop(0) + line) > 50);
  const int mid = v.rowTop(0) + line / 2;
  CHECK(!c.isBlack(view::MARGIN_X + adv, mid));  // 커서 없음
  v.row(0, rowOf("가", 1, -1, 0, false));
  CHECK(c.isBlack(view::MARGIN_X + adv, mid));  // 글자 뒤 커서 막대
  CHECK(blackIn(c, view::MARGIN_X + adv + 3, v.rowTop(0), canvas::W, v.rowTop(0) + line) == 0);

  // 조합 중 글자: 검은 글자 + 밑줄, 커서 막대는 그 글자 뒤(검정 칸으로 글자를 덮지 않는다, 2026-12-03 사용자 요청)
  c.clear();
  v.row(0, rowOf("가", -1, 0, 0, false));
  CHECK(!c.isBlack(view::MARGIN_X, v.rowTop(0) + 1));                 // 칸 모서리는 흰색
  CHECK(c.isBlack(view::MARGIN_X + adv / 2, v.rowTop(0) + line - 3));  // 밑줄
  CHECK(c.isBlack(view::MARGIN_X + adv, mid));                         // 글자 뒤 커서 막대
  {
    std::vector<uint8_t> plain(canvas::BYTES);
    canvas::Canvas pc(plain.data(), false);
    view::View pv(pc, body, small);
    pv.row(0, rowOf("가", -1, -1, 0, false));
    int same = 0;  // 글자 자리(밑줄 위)는 보통 글자와 똑같다
    for (int y = v.rowTop(0); y < v.rowTop(0) + line - 5; ++y)
      for (int x = view::MARGIN_X; x < view::MARGIN_X + adv - 1; ++x) same += c.isBlack(x, y) == pc.isBlack(x, y);
    CHECK(same == (line - 5) * (adv - 1));
  }

  // 고른 줄(Ctrl+A): 글 자리를 검정으로 칠하고 글자는 흰색(뒤집기). 글 뒤는 흰색 그대로
  {
    std::vector<uint8_t> plain(canvas::BYTES);
    canvas::Canvas pc(plain.data(), false);
    view::View pv(pc, body, small);
    pv.row(0, rowOf("가", -1, -1, 0, false));
    c.clear();
    editor::Editor::Row sel = rowOf("가", -1, -1, 0, false);
    sel.selected = true;
    v.row(0, sel);
    CHECK(c.isBlack(view::MARGIN_X, v.rowTop(0) + 1));  // 칸 모서리가 검정
    int inv = 0;  // 글자 칸은 보통 글자와 정반대
    for (int y = v.rowTop(0); y < v.rowTop(0) + line; ++y)
      for (int x = view::MARGIN_X; x < view::MARGIN_X + adv; ++x) inv += c.isBlack(x, y) != pc.isBlack(x, y);
    CHECK(inv == line * adv);
    CHECK(blackIn(c, view::MARGIN_X + adv + 8, v.rowTop(0), canvas::W, v.rowTop(0) + line) == 0);
    CHECK(blackIn(c, 0, v.rowTop(1), canvas::W, v.rowTop(1) + line) == 0);  // 이웃 줄은 그대로

    c.clear();
    editor::Editor::Row empty = rowOf("", -1, -1, 0, false);
    empty.selected = true;
    v.row(0, empty);
    CHECK(blackIn(c, view::MARGIN_X, v.rowTop(0), view::MARGIN_X + 6, v.rowTop(0) + line) == 6 * line);  // 빈 줄도 작은 검정 칸

    c.clear();
    editor::Editor::Row item = rowOf("a", -1, -1, view::BULLET_SPACE, true);
    item.selected = true;
    v.row(0, item);
    CHECK(c.isBlack(view::MARGIN_X + 1, v.rowTop(0) + 1));  // 항목은 글머리표 자리부터 칠한다
  }

  // 글머리표는 들여 쓴 자리 앞(BULLET_SPACE)에
  c.clear();
  v.row(0, rowOf("a", -1, -1, view::BULLET_SPACE, true));
  CHECK(blackIn(c, view::MARGIN_X, v.rowTop(0), view::MARGIN_X + view::BULLET_SPACE, v.rowTop(0) + line) > 5);

  // 맨 위 줄: 바닥에 가는 줄, 긴 제목은 잘리고 저장 시각은 오른쪽 끝에 남는다
  c.fill(0, 0, canvas::W, canvas::H, true);
  std::string longTitle;
  for (int i = 0; i < 60; ++i) longTitle += "가";
  view::Status st = statusOf("01_가.txt · 저장됨 · 3자", longTitle.c_str(), "(저장 13:42)");
  v.header(st);
  CHECK(c.isBlack(0, view::HEADER_H - 1) && c.isBlack(canvas::W - 1, view::HEADER_H - 2));
  CHECK(!c.isBlack(canvas::W - 1, 0));  // 칸을 먼저 흰색으로
  const int savedW = canvas::textWidth(small, "(저장 13:42)");
  CHECK(blackIn(c, canvas::W - view::MARGIN_X - savedW, 0, canvas::W - view::MARGIN_X, view::HEADER_H - 2) > 30);
  CHECK(blackIn(c, canvas::W - view::MARGIN_X + 1, 0, canvas::W, view::HEADER_H - 2) == 0);
  CHECK(c.isBlack(5, view::HEADER_H));  // 그 아래는 건드리지 않는다

  // 상태 막대: 막대 위 끝부터 화면 끝까지 검정, 흰 글자가 왼쪽과 오른쪽 끝에 있다
  c.clear();
  v.status(st);
  CHECK(c.isBlack(0, view::BAR_TOP) && c.isBlack(canvas::W - 1, canvas::H - 1));
  CHECK(!c.isBlack(0, view::BAR_TOP - 1));
  CHECK(blackIn(c, 0, view::BAR_TOP, 200, canvas::H) < 200 * (canvas::H - view::BAR_TOP));
  CHECK(blackIn(c, canvas::W - 120, view::BAR_TOP, canvas::W, canvas::H) < 120 * (canvas::H - view::BAR_TOP));
  // 왼쪽 글이 넘쳐도 오른쪽 조각은 그대로 그린다
  std::string longLeft;
  for (int i = 0; i < 80; ++i) longLeft += "가";
  view::Status st2 = statusOf(longLeft.c_str(), "t", "");
  c.clear();
  v.status(st2);
  std::vector<uint8_t> a(buf);
  c.clear();
  v.status(statusOf("짧음", "t", ""));
  int same = 0;
  for (int y = view::BAR_TOP; y < canvas::H; ++y)
    for (int x = canvas::W - 300; x < canvas::W; ++x) {
      bool ba = (a[y * canvas::STRIDE + x / 8] & (0x80 >> (x % 8))) == 0;
      same += ba == c.isBlack(x, y);
    }
  CHECK(same == 300 * (canvas::H - view::BAR_TOP));

  // Stick 칸이 빈 글이면(키보드가 X4 에 바로 붙고 Stick 이 없다) 전지 그림도 그리지 않는다
  {
    auto leftmostWhite = [&](const view::Status& s) {
      c.clear();
      v.status(s);
      for (int x = 100; x < canvas::W; ++x)
        for (int y = view::BAR_TOP; y < canvas::H; ++y)
          if (!c.isBlack(x, y)) return x;
      return canvas::W;
    };
    view::Status withStick = statusOf("짧음", "t", "");
    view::Status noStick = withStick;
    noStick.stick[0] = 0;
    noStick.stickLevel = -1;
    const int moved = leftmostWhite(noStick) - leftmostWhite(withStick);
    CHECK(moved >= canvas::textWidth(small, "Stick 80%") + 40);
  }

  // 서명: 바뀐 조각만 다시 그린다
  view::Status st3 = st;
  st3.stickLevel = 50;
  CHECK(view::hashStatus(st3) != view::hashStatus(st));
  CHECK(view::hashHeader(st3) == view::hashHeader(st));
  snprintf(st3.saved, sizeof(st3.saved), "(저장 13:43)");
  CHECK(view::hashHeader(st3) != view::hashHeader(st));

  // 알림 화면: 화면을 지우고 가운데에. 줄이 많아도 화면 안
  c.fill(0, 0, canvas::W, canvas::H, true);
  const char* msg[] = {"저장 칸을 열지 못했습니다.", "", "다시 켜 보십시오."};
  v.lines(msg, 3);
  CHECK(!c.isBlack(0, 0) && !c.isBlack(canvas::W - 1, canvas::H - 1));
  CHECK(blackIn(c, 0, 0, canvas::W, canvas::H) > 200);
  for (int n = 1; n <= 12; ++n) {
    int top, step;
    view::linesLayout(body, n, &top, &step);
    CHECK(top >= 0 && step >= body.cellHeight());
    CHECK(top + (n - 1) * step + body.cellHeight() <= canvas::H);
  }

  // 책 쪽: 화면을 지우고 맨 위 줄 · 글 줄 · 상태 막대를 그린다. 줄이 적으면 나머지 줄은 비운다.
  c.fill(0, 0, canvas::W, canvas::H, true);
  std::vector<editor::Editor::Row> pageRows;
  pageRows.push_back(rowOf("Ted: Hi", -1, -1, 0, false));
  pageRows.push_back(rowOf("there", -1, -1, view::INDENT_STEP, false));
  v.page(statusOf("책 1/4", "The Intern", "3 / 193쪽"), pageRows);
  CHECK(c.isBlack(0, view::HEADER_H - 1));                                                             // 맨 위 줄
  CHECK(blackIn(c, view::MARGIN_X, v.rowTop(0), view::MARGIN_X + 40, v.rowTop(0) + line) > 20);       // 첫 줄
  CHECK(blackIn(c, 0, v.rowTop(1), view::MARGIN_X + view::INDENT_STEP, v.rowTop(1) + line) == 0);      // 들여 씀
  CHECK(blackIn(c, view::MARGIN_X + view::INDENT_STEP, v.rowTop(1), canvas::W, v.rowTop(1) + line) > 20);
  CHECK(blackIn(c, 0, v.rowTop(2), canvas::W, view::BAR_TOP) == 0);                                    // 남은 줄
  CHECK(c.isBlack(0, view::BAR_TOP) && c.isBlack(canvas::W - 1, canvas::H - 1));                       // 상태 막대

  // 잠 화면: 아래 막대에 안내 글
  c.clear();
  v.off("메모는 저장되었습니다");
  CHECK(c.isBlack(0, view::BAR_TOP) && c.isBlack(canvas::W - 1, canvas::H - 1));
  CHECK(blackIn(c, 0, view::BAR_TOP, canvas::W, canvas::H) < canvas::W * (canvas::H - view::BAR_TOP));

  // 잠 화면 그림(800×480 1비트, 줄마다 100바이트, 왼쪽 비트가 MSB, 1 = 검정): 그림대로 그리고 막대는 그 위에
  std::vector<uint8_t> art(canvas::W * canvas::H / 8, 0);
  art[10 * (canvas::W / 8) + 1] = 0x20;  // (10, 10) 한 점
  for (int x = 100; x < 300; ++x) art[200 * (canvas::W / 8) + x / 8] |= (uint8_t)(0x80 >> (x % 8));  // 200줄의 띠
  c.fill(0, 0, canvas::W, canvas::H, true);
  v.off("메모는 저장되었습니다", art.data(), art.size());
  CHECK(c.isBlack(10, 10) && !c.isBlack(9, 10) && !c.isBlack(11, 10) && !c.isBlack(10, 9));
  CHECK(blackIn(c, 100, 200, 300, 201) == 200 && !c.isBlack(99, 200) && !c.isBlack(300, 200));
  CHECK(blackIn(c, 0, 0, canvas::W, view::BAR_TOP) == 201);  // 그 밖은 흰색(이름 글자를 그리지 않는다)
  CHECK(c.isBlack(0, view::BAR_TOP) && c.isBlack(canvas::W - 1, canvas::H - 1));
  // 크기가 맞지 않는 그림은 쓰지 않고 이름 글자를 그린다
  c.clear();
  v.off("메모는 저장되었습니다", art.data(), art.size() - 1);
  CHECK(blackIn(c, 0, 0, canvas::W, view::BAR_TOP) > 100);
}

// 책 묶음: 메모리에 든 묶음을 읽는 ReadFn
static bool memRead(void* ctx, uint32_t off, void* buf, size_t len) {
  const std::string* s = static_cast<const std::string*>(ctx);
  if (off > s->size() || len > s->size() - off) return false;
  memcpy(buf, s->data() + off, len);
  return true;
}

static int widthOfUtf8(const font::BitmapFont& f, const std::string& s) {
  int w = 0;
  const char* p = s.c_str();
  while (*p) {
    uint32_t cp;
    p = canvas::nextCodePoint(p, &cp);
    w += f.advance(cp);
  }
  return w;
}

static void bookTests(const char* bodyPath) {
  std::vector<uint8_t> data;
  font::BitmapFont f;
  if (!readFont(bodyPath, data, f)) {
    printf("  글꼴 없음, 책 시험 건너뜀\n");
    ++g_fail;
    return;
  }
  const int W = 300, HANG = 26;

  // 나누기: 짧으면 한 줄, 길면 낱말에서 나누고 둘째 줄부터 들여 쓴다. 폭을 넘지 않는다.
  std::vector<book::Line> one = book::wrap(f, "Ted: Hello", W, HANG);
  CHECK(one.size() == 1 && one[0].text == "Ted: Hello" && !one[0].hang);
  const std::string para =
      "Narrator: Kids, I am going to tell you an incredible story. The story of how I met your mother";
  std::vector<book::Line> many = book::wrap(f, para, W, HANG);
  CHECK(many.size() >= 3);
  std::string joined;
  bool widthsOk = true;
  for (size_t i = 0; i < many.size(); ++i) {
    widthsOk = widthsOk && widthOfUtf8(f, many[i].text) <= (i == 0 ? W : W - HANG);
    widthsOk = widthsOk && many[i].hang == (i > 0) && !many[i].text.empty() && many[i].text[0] != ' ';
    joined += (i ? " " : "") + many[i].text;
  }
  CHECK(widthsOk);
  CHECK(joined == para);  // 낱말을 자르지 않았다
  // 빈칸 없는 긴 낱말은 글자에서 자른다
  std::string longWord(80, 'm');
  std::vector<book::Line> cut = book::wrap(f, longWord, W, HANG);
  std::string back;
  bool cutOk = cut.size() >= 2;
  for (size_t i = 0; i < cut.size(); ++i) {
    cutOk = cutOk && widthOfUtf8(f, cut[i].text) <= (i == 0 ? W : W - HANG);
    back += cut[i].text;
  }
  CHECK(cutOk && back == longWord);
  CHECK(book::wrap(f, "", W, HANG).size() == 1);  // 빈 문단은 빈 줄 하나

  // 글꼴에 없는 문장 부호는 비슷한 글자로 바꾼다
  int missing = 0;
  const std::string norm = book::normalize(f, "I\xE2\x80\x99m \xE2\x80\x9Chi\xE2\x80\x9D\xE2\x80\xA6", &missing);
  CHECK(missing == 0);
  for (const char* p = norm.c_str(); *p;) {
    uint32_t cp;
    p = canvas::nextCodePoint(p, &cp);
    CHECK(f.has(cp));
  }

  // 묶기와 읽기: 장 제목은 새 쪽에서 시작한다
  std::vector<book::Source> src(2);
  src[0].title = "The Intern";
  for (int i = 0; i < 30; ++i) src[0].paras.push_back("Ben: line " + std::to_string(i));
  src[1].title = "HIMYM";
  src[1].paras.push_back("# Episode 01");
  src[1].paras.push_back("Ted: Hi");
  src[1].paras.push_back("# Episode 02");
  src[1].paras.push_back(para);
  const int ROWS = 11;
  const std::string bin = book::pack(f, src, ROWS, W, HANG);
  book::Shelf s;
  CHECK(s.open(memRead, (void*)&bin, (uint32_t)bin.size(), ROWS, W));
  CHECK(s.count() == 2);
  CHECK(s.title(0) == "The Intern" && s.title(1) == "HIMYM");
  CHECK(s.pages(0) == 3);  // 30줄 = 11 + 11 + 8
  std::vector<book::Line> pg;
  CHECK(s.page(0, 0, pg) && pg.size() == 11 && pg[0].text == "Ben: line 0" && pg[10].text == "Ben: line 10");
  CHECK(s.page(0, 2, pg) && pg.size() == 8 && pg[7].text == "Ben: line 29");
  CHECK(s.pages(1) == 2);
  CHECK(s.page(1, 0, pg) && pg.size() == 3 && pg[0].text == "Episode 01" && pg[1].text.empty() && pg[2].text == "Ted: Hi");
  CHECK(s.page(1, 1, pg) && pg[0].text == "Episode 02" && pg.size() == 2 + many.size());
  CHECK(pg.size() >= 4 && !pg[2].hang && pg[3].hang);  // 이어지는 줄은 들여 쓴다
  CHECK(!s.page(1, 2, pg) && !s.page(2, 0, pg) && !s.page(-1, 0, pg));

  // 맞지 않는 묶음은 열지 않는다
  book::Shelf bad;
  CHECK(!bad.open(memRead, (void*)&bin, (uint32_t)bin.size(), ROWS + 1, W));  // 글꼴 · 배치가 바뀌었다
  CHECK(!bad.open(memRead, (void*)&bin, (uint32_t)bin.size(), ROWS, W + 1));
  std::string broken = bin;
  broken[0] = 'Y';
  CHECK(!bad.open(memRead, (void*)&broken, (uint32_t)broken.size(), ROWS, W));
  const std::string shortBin = bin.substr(0, bin.size() - 10);
  CHECK(!bad.open(memRead, (void*)&shortBin, (uint32_t)shortBin.size(), ROWS, W));
  const std::string erased(4096, '\xFF');  // 지운 플래시
  CHECK(!bad.open(memRead, (void*)&erased, (uint32_t)erased.size(), ROWS, W));
  CHECK(bad.count() == 0);
}

// 맞춤 빠른 파형(2026-12-04 실험): 바뀌는 점(L1 · L2)만 첫 묶음 A 단계에서 서로 반대 전압으로 민다
static void waveTests() {
  uint8_t t[wave::LUT_BYTES];
  CHECK(!wave::build(0, t) && !wave::build(-1, t) && !wave::build(wave::COUNT, t));
  CHECK(wave::frames(0) == 0 && wave::frames(wave::COUNT) == 0);
  for (int v = 1; v < wave::COUNT; ++v) {
    memset(t, 0xEE, sizeof(t));
    CHECK(wave::build(v, t));
    bool still = true;  // 바뀌지 않는 점(L0 · L3)과 VCOM(L4)은 움직이지 않는다
    for (int i = 0; i < 10; ++i) still = still && t[i] == 0 && t[30 + i] == 0 && t[40 + i] == 0;
    CHECK(still);
    CHECK((t[10] == 0x80 && t[20] == 0x40) || (t[10] == 0x40 && t[20] == 0x80));
    bool rest = true;
    for (int i = 1; i < 10; ++i) rest = rest && t[10 + i] == 0 && t[20 + i] == 0;
    CHECK(rest);
    CHECK(t[50] == wave::frames(v) && wave::frames(v) > 0);
    bool tp = true;  // 첫 묶음 A 단계만 프레임이 있다
    for (int i = 51; i < 100; ++i) tp = tp && t[i] == 0;
    CHECK(tp);
    bool fr = true;
    for (int i = 100; i < 105; ++i) fr = fr && t[i] == 0x8F;
    CHECK(fr);
    // 전압은 SUMI 의 회색 파형과 같다(이 패널에서 돈 값)
    CHECK(t[105] == 0x17 && t[106] == 0x41 && t[107] == 0xA8 && t[108] == 0x32 && t[109] == 0x30);
  }
  uint8_t a[wave::LUT_BYTES], b[wave::LUT_BYTES];
  CHECK(wave::build(1, a) && wave::build(3, b));
  CHECK(a[10] == b[20] && a[20] == b[10]);  // 1 · 3 은 극이 반대
  CHECK(wave::frames(1) == wave::frames(3) && wave::frames(2) == wave::frames(4));
  CHECK(wave::frames(2) < wave::frames(1));
  // 2026-12-04 사용자가 고른 기본값: 2번(4프레임, 실측 20ms). 칩 기본(418ms)이 아니다
  CHECK(wave::DEFAULT_VARIANT == 2 && wave::frames(wave::DEFAULT_VARIANT) == 4);
}

// HID 보고서 지도 → 키보드 입력 보고서 ID(X4 가 BLE 키보드를 바로 받을 때)
static void hidmapTests() {
  // HID 규격 부록 B.1 의 부트 키보드(보고서 ID 없음) → ID 0 하나
  const uint8_t boot[] = {0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7, 0x15, 0x00,
                          0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02, 0x95, 0x01, 0x75, 0x08, 0x81, 0x01,
                          0x95, 0x05, 0x75, 0x01, 0x05, 0x08, 0x19, 0x01, 0x29, 0x05, 0x91, 0x02, 0x95, 0x01,
                          0x75, 0x03, 0x91, 0x01, 0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x25, 0x65, 0x05, 0x07,
                          0x19, 0x00, 0x29, 0x65, 0x81, 0x00, 0xC0};
  hidmap::Keyboards k = hidmap::keyboardInputs(boot, sizeof(boot));
  CHECK(k.count == 1 && k.ids[0] == 0);
  CHECK(hidmap::has(k, 0) && !hidmap::has(k, 1));

  // 마우스(ID 2) · 키보드(ID 1) · 소비자 키(ID 3)가 한 지도에 → 키보드 ID 1 만
  const uint8_t combo[] = {
      0x05, 0x01, 0x09, 0x02, 0xA1, 0x01, 0x85, 0x02, 0x09, 0x01, 0xA1, 0x00, 0x05, 0x09, 0x19, 0x01, 0x29,
      0x03, 0x15, 0x00, 0x25, 0x01, 0x95, 0x03, 0x75, 0x01, 0x81, 0x02, 0x95, 0x01, 0x75, 0x05, 0x81, 0x01,
      0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x02, 0x81, 0x06, 0xC0,
      0xC0,
      0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x85, 0x01, 0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7, 0x15, 0x00, 0x25,
      0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02, 0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x25, 0x65, 0x19, 0x00,
      0x29, 0x65, 0x81, 0x00, 0x05, 0x08, 0x19, 0x01, 0x29, 0x05, 0x95, 0x05, 0x75, 0x01, 0x91, 0x02, 0xC0,
      0x05, 0x0C, 0x09, 0x01, 0xA1, 0x01, 0x85, 0x03, 0x15, 0x00, 0x26, 0xFF, 0x03, 0x19, 0x00, 0x2A, 0xFF,
      0x03, 0x75, 0x10, 0x95, 0x01, 0x81, 0x00, 0xC0};
  k = hidmap::keyboardInputs(combo, sizeof(combo));
  CHECK(k.count == 1 && k.ids[0] == 1);
  CHECK(!hidmap::has(k, 2) && !hidmap::has(k, 3));

  // 보고서 ID 를 묶음 앞에 둔 지도 · 4바이트 쓰임(쪽 0x0001, 쓰임 0x0006) · 키보드 둘(ID 4, 1)
  const uint8_t two[] = {0x85, 0x04, 0x0B, 0x06, 0x00, 0x01, 0x00, 0xA1, 0x01, 0x05, 0x07, 0x19, 0x00, 0x29,
                         0x65, 0x75, 0x08, 0x95, 0x06, 0x81, 0x00, 0xC0,
                         0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x85, 0x01, 0x05, 0x07, 0x75, 0x08, 0x95, 0x07,
                         0x81, 0x00, 0xC0};
  k = hidmap::keyboardInputs(two, sizeof(two));
  CHECK(k.count == 2 && hidmap::has(k, 4) && hidmap::has(k, 1));

  // 키보드 안의 작은 묶음(논리 묶음)도 키보드다. 같은 ID 를 두 번 세지 않는다.
  const uint8_t nested[] = {0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x85, 0x05, 0xA1, 0x02, 0x05, 0x07, 0x75, 0x08,
                            0x95, 0x01, 0x81, 0x02, 0xC0, 0x95, 0x06, 0x81, 0x00, 0xC0};
  k = hidmap::keyboardInputs(nested, sizeof(nested));
  CHECK(k.count == 1 && k.ids[0] == 5);

  // Push · Pop 으로 보고서 ID 를 되돌린다(키보드 ID 7 → Push → ID 9 의 소비자 → Pop → 키보드 입력은 ID 7)
  const uint8_t pushPop[] = {0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x85, 0x07, 0xA4, 0x85, 0x09, 0xB4,
                             0x05, 0x07, 0x75, 0x08, 0x95, 0x07, 0x81, 0x00, 0xC0};
  k = hidmap::keyboardInputs(pushPop, sizeof(pushPop));
  CHECK(k.count == 1 && k.ids[0] == 7);

  // 긴 항목(0xFE)은 건너뛴다
  const uint8_t longItem[] = {0xFE, 0x02, 0x10, 0xAA, 0xBB, 0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x85, 0x02,
                              0x81, 0x00, 0xC0};
  k = hidmap::keyboardInputs(longItem, sizeof(longItem));
  CHECK(k.count == 1 && k.ids[0] == 2);

  // 키보드가 없는 지도(마우스만), 빈 지도, 잘린 지도(항목 길이가 끝을 넘음)
  const uint8_t mouseOnly[] = {0x05, 0x01, 0x09, 0x02, 0xA1, 0x01, 0x85, 0x02, 0x81, 0x02, 0xC0};
  CHECK(hidmap::keyboardInputs(mouseOnly, sizeof(mouseOnly)).count == 0);
  CHECK(hidmap::keyboardInputs(nullptr, 0).count == 0);
  const uint8_t cut[] = {0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x85, 0x03, 0x81, 0x00, 0x26, 0xFF};
  k = hidmap::keyboardInputs(cut, sizeof(cut));
  CHECK(k.count == 1 && k.ids[0] == 3);  // 잘린 곳 앞까지는 읽는다

  // 묶음 깊이가 한도를 넘어도 망가지지 않는다. 닫는 것이 더 많아도 된다.
  std::vector<uint8_t> deep = {0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x85, 0x06};
  for (int i = 0; i < 40; ++i) deep.push_back(0xA1), deep.push_back(0x02);
  deep.push_back(0x81), deep.push_back(0x00);
  for (int i = 0; i < 45; ++i) deep.push_back(0xC0);
  deep.push_back(0x85), deep.push_back(0x08), deep.push_back(0x81), deep.push_back(0x00);
  k = hidmap::keyboardInputs(deep.data(), deep.size());
  CHECK(hidmap::has(k, 6) && !hidmap::has(k, 8));

  // 키보드 ID 가 한도(MAX_IDS)보다 많으면 앞의 것만
  std::vector<uint8_t> many;
  for (int id = 1; id <= hidmap::MAX_IDS + 2; ++id) {
    const uint8_t one[] = {0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x85, (uint8_t)id, 0x81, 0x00, 0xC0};
    many.insert(many.end(), one, one + sizeof(one));
  }
  k = hidmap::keyboardInputs(many.data(), many.size());
  CHECK(k.count == hidmap::MAX_IDS && k.ids[0] == 1 && !hidmap::has(k, hidmap::MAX_IDS + 1));
}

// X4 가 BLE 키보드를 바로 받을 때의 입력 고리(Stick main.cpp 의 Pipeline · inputTask 를 옮김)
static std::vector<memolink::Packet> g_keyinOut;
static void keyinSink(const memolink::Packet& p, void* ctx) {
  CHECK(ctx == &g_keyinOut);
  g_keyinOut.push_back(p);
}

// 없는 자리는 빈 꾸러미(시험이 넘어지지 않고 실패로 센다)
static memolink::Packet pk(const std::vector<memolink::Packet>& v, size_t i) {
  return i < v.size() ? v[i] : memolink::Packet();
}

static void press(keyin::Pipeline& pl, uint8_t mods, uint8_t key, uint32_t now) {
  const uint8_t keys[6] = {key, 0, 0, 0, 0, 0};
  pl.report(mods, keys, now);
}

static void keyinTests() {
  using input::Command;
  const uint8_t none[6] = {0, 0, 0, 0, 0, 0};
  std::vector<memolink::Packet>& out = g_keyinOut;

  // 처음은 영문. a 를 치면 글자 a, 키보드 깃발이 선다
  {
    out.clear();
    keyin::Pipeline pl(keyinSink, &out);
    CHECK(!pl.ko() && !pl.caps() && !pl.composing());
    press(pl, 0, 0x04, 0);
    CHECK(out.size() == 1 && pk(out, 0).type == memolink::PacketType::Edit);
    CHECK(pk(out, 0).textLen == 1 && pk(out, 0).text[0] == 'a' && pk(out, 0).preedit == 0);
    CHECK((pk(out, 0).flags & memolink::FLAG_KEYBOARD) && !(pk(out, 0).flags & memolink::FLAG_KO));
    pl.report(0, none, 10);  // 떼기: 바뀐 것이 없으니 꾸러미도 없다
    CHECK(out.size() == 1);
  }

  // 오른쪽 Alt 로 한글 → ㅎ ㅏ ㄴ 조합 → commit 으로 확정
  {
    out.clear();
    keyin::Pipeline pl(keyinSink, &out);
    pl.report(0x40, none, 0);  // 오른쪽 Alt
    CHECK(pl.ko());
    CHECK(out.size() == 1 && (pk(out, 0).flags & memolink::FLAG_MODE_CHANGED) && (pk(out, 0).flags & memolink::FLAG_KO));
    pl.report(0, none, 5);
    press(pl, 0, 0x0A, 10);  // g → ㅎ
    pl.report(0, none, 20);
    press(pl, 0, 0x0E, 30);  // k → ㅏ
    pl.report(0, none, 40);
    press(pl, 0, 0x16, 50);  // s → ㄴ
    pl.report(0, none, 60);
    CHECK(out.size() == 4 && pk(out, 3).preedit == 0xD55C && pk(out, 3).textLen == 0);  // 한
    CHECK(pl.composing());
    pl.commit();
    CHECK(out.size() == 5 && pk(out, 4).textLen == 1 && pk(out, 4).text[0] == 0xD55C && pk(out, 4).preedit == 0);
    CHECK(!pl.composing());
    pl.commit();  // 확정할 것이 없으면 꾸러미가 없다
    CHECK(out.size() == 5);
  }

  // Backspace 되풀이: 450ms 뒤 시작, 45ms 마다, 떼면 그친다. tick 은 다음까지 남은 시간을 준다
  {
    out.clear();
    keyin::Pipeline pl(keyinSink, &out);
    CHECK(pl.tick(0) == keyin::NO_WAIT);
    press(pl, 0, 0x2A, 1000);
    CHECK(out.size() == 1 && pk(out, 0).cmd == (uint8_t)Command::Backspace);
    CHECK(pl.tick(1000) == keyin::REPEAT_DELAY_MS);
    CHECK(pl.tick(1449) == 1 && out.size() == 1);
    CHECK(pl.tick(1450) == keyin::REPEAT_INTERVAL_MS && out.size() == 2);
    CHECK(pk(out, 1).cmd == (uint8_t)Command::Backspace);
    pl.tick(1495);
    CHECK(out.size() == 3);
    pl.report(0, none, 1500);
    CHECK(pl.tick(1600) == keyin::NO_WAIT && out.size() == 3);
  }

  // 글자 되풀이는 8초에서 멈춘다(키가 눌린 채 끊긴 보고서를 막는다)
  {
    out.clear();
    keyin::Pipeline pl(keyinSink, &out);
    press(pl, 0, 0x04, 0);
    for (uint32_t t = 0; t <= 9000; t += 5) pl.tick(t);
    const size_t n = out.size();
    CHECK(n > 100 && n < 200);
    CHECK(pl.tick(9500) == keyin::NO_WAIT && out.size() == n);
  }

  // 수정 키만 바뀌어도 되풀이는 이어진다(Shift 를 누른 채 a 를 누르고 있다)
  {
    out.clear();
    keyin::Pipeline pl(keyinSink, &out);
    press(pl, 0x02, 0x04, 0);
    CHECK(out.size() == 1 && pk(out, 0).text[0] == 'A');
    pl.tick(450);
    CHECK(out.size() == 2 && pk(out, 1).text[0] == 'A');
  }

  // 끊김: 조합 글자를 확정하고 되풀이를 멈춘다. 다시 붙은 뒤 같은 키 보고서는 새로 눌린 키다
  {
    out.clear();
    keyin::Pipeline pl(keyinSink, &out);
    pl.report(0x40, none, 0);
    pl.report(0, none, 1);
    press(pl, 0, 0x0A, 10);  // ㅎ 을 누른 채
    pl.disconnected();
    CHECK(pk(out, out.size() - 1).textLen == 1 && pk(out, out.size() - 1).text[0] == 0x314E && pk(out, out.size() - 1).preedit == 0);
    const size_t n = out.size();
    CHECK(pl.tick(2000) == keyin::NO_WAIT && out.size() == n);
    press(pl, 0, 0x0A, 3000);
    CHECK(out.size() == n + 1 && pk(out, out.size() - 1).preedit == 0x314E);
    CHECK(pl.ko());  // 한/영은 끊겨도 그대로
  }

  // Caps Lock 깃발
  {
    out.clear();
    keyin::Pipeline pl(keyinSink, &out);
    press(pl, 0, 0x39, 0);
    CHECK(pl.caps() && (pk(out, out.size() - 1).flags & memolink::FLAG_CAPS));
  }

  // 단축키(Ctrl+S)는 cmd Shortcut 과 수정 키를 싣는다
  {
    out.clear();
    keyin::Pipeline pl(keyinSink, &out);
    press(pl, 0x01, 0x16, 0);
    CHECK(out.size() == 1 && pk(out, 0).cmd == (uint8_t)Command::Shortcut && pk(out, 0).shortcut == 's');
    CHECK(pk(out, 0).modifiers & 0x01);
  }
}

// X4 가 가로채는 단축키(Ctrl+W Wi-Fi, Ctrl+9 파형, Ctrl+R 화면 새로 그리기)
static void hotkeyTests() {
  using input::Command;
  auto pk = [](Command c, char sc, uint8_t mods) {
    memolink::Packet p;
    p.cmd = (uint8_t)c;
    p.shortcut = sc;
    p.modifiers = mods;
    return p;
  };
  const uint8_t LCTRL = 0x01, LALT = 0x04, LGUI = 0x08, RCTRL = 0x10, LSHIFT = 0x02;
  CHECK(hotkey::of(pk(Command::Shortcut, 'w', LCTRL)) == hotkey::Key::Wifi);
  CHECK(hotkey::of(pk(Command::Shortcut, 'W', LCTRL | LSHIFT)) == hotkey::Key::Wifi);
  CHECK(hotkey::of(pk(Command::Shortcut, 'w', LGUI)) == hotkey::Key::Wifi);
  CHECK(hotkey::of(pk(Command::Shortcut, '9', RCTRL)) == hotkey::Key::Wave);
  CHECK(hotkey::of(pk(Command::Shortcut, 'r', LCTRL)) == hotkey::Key::Refresh);
  CHECK(hotkey::of(pk(Command::Shortcut, 'R', LCTRL | LSHIFT)) == hotkey::Key::Refresh);
  CHECK(hotkey::of(pk(Command::Shortcut, 'r', LGUI)) == hotkey::Key::Refresh);
  // 왼쪽 Alt 만으로는 가로채지 않는다(편집기 몫)
  CHECK(hotkey::of(pk(Command::Shortcut, 'r', LALT)) == hotkey::Key::None);
  // 편집기가 하는 단축키 · 글쇠가 아닌 명령은 None
  CHECK(hotkey::of(pk(Command::Shortcut, 's', LCTRL)) == hotkey::Key::None);
  CHECK(hotkey::of(pk(Command::Shortcut, 'a', LCTRL)) == hotkey::Key::None);
  CHECK(hotkey::of(pk(Command::Enter, 'r', LCTRL)) == hotkey::Key::None);
  memolink::Packet st = pk(Command::Shortcut, 'r', LCTRL);
  st.type = memolink::PacketType::Status;  // 편집 꾸러미만 본다
  CHECK(hotkey::of(st) == hotkey::Key::None);
}

int main(int argc, char** argv) {
  ladderTests();
  batteryTests();
  debounceTests();
  canvasTests();
  utf8Tests();
  fontTests(argc > 1 ? argv[1] : "../main/font/hmf26.bin");
  viewTests(argc > 1 ? argv[1] : "../main/font/hmf26.bin", argc > 2 ? argv[2] : "../main/font/hmf19.bin");
  bookTests(argc > 1 ? argv[1] : "../main/font/hmf26.bin");
  waveTests();
  hidmapTests();
  keyinTests();
  hotkeyTests();
  printf("결과: %d PASS, %d FAIL\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
