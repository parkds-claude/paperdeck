#pragma once
//
// Editor — 메모 화면(PaperDIY)의 편집기 핵심. 화면 그리기와 파일은 펌웨어가 한다.
//
// CoreInk 가 보낸 편집(글자 · 명령 · 조합 글자)을 받아 글을 고치고,
// 글을 화면 폭에 맞춰 줄로 나누고(영문 · 한글 모두 빈칸에서 먼저 끊는다),
// 커서가 보이도록 화면을 넘긴다. 화면 한 줄(row)마다 서명을 주어,
// 펌웨어는 서명이 바뀐 줄만 다시 그린다(전자종이 부분 갱신).
//
// 다이널리스트처럼 쓴다(2026-12-03, paperdiy-memo/docs/2026-12-03-outline-editor.md).
//   - 첫 문단은 제목이다. 둘째 문단부터는 항목이고, 화면이 앞에 글머리표(•)를 그린다.
//   - 항목의 단계는 문단 앞의 탭 수다(0..MAX_LEVEL). 글(text_)과 저장 파일에 탭으로 들어 있다.
//     탭은 문단 앞에만 있다. 제목에는 없다. 커서는 탭 자리에 서지 않는다.
//   - Tab / Shift+Tab: 항목과 딸린 항목(바로 아래의 더 깊은 항목들)의 단계를 바꾼다.
//     Shift+Tab 으로 뺀 항목은 원래 부모의 남은 자식 뒤로 간다.
//   - Enter: 같은 단계의 새 항목. 자식이 있는 항목 끝에서는 첫 자식 자리.
//   - Ctrl+Shift+위 · 아래: 항목을 딸린 항목과 함께 같은 단계의 앞 · 뒤 항목과 바꾼다.
//   - Ctrl+A: 글 전체를 고른다. 이어서 Backspace · Delete 면 모두 지운다. 다른 키는 고르기만 푼다.
//
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace editor {

// 글자 폭(점). 제어 글자는 0.
class Metrics {
 public:
  virtual ~Metrics() {}
  virtual int advance(uint32_t cp) const = 0;
};

class Editor {
 public:
  // InsertDate(Ctrl+1): 편집기는 시계를 모른다. 부른 쪽이 오늘 날짜를 apply 의 text 로 넣는다.
  enum class Action { None, Save, NewFile, NextFile, PrevFile, InsertDate };
  static const int TAB_SPACES = 4;  // 단계가 아닌 탭(제목 · 글 중간)을 읽을 때 바꿔 넣는 빈칸 수
  static const int MAX_LEVEL = 8;   // 가장 깊은 단계

  // 들여쓰기 폭(점). step: 한 단계, bullet: 글머리표 자리(항목 글은 이만큼 더 들어간다)
  struct Indent {
    int step;
    int bullet;
    explicit Indent(int s = 0, int b = 0) : step(s), bullet(b) {}
  };

  struct Row {
    std::vector<uint32_t> cps;  // 이 줄에 그릴 글자(조합 글자 포함, 줄바꿈 · 단계 탭 제외)
    int preeditCol;             // cps 안에서 조합 글자 자리. 없으면 -1
    int cursorCol;              // 커서 막대 자리(이 글자 앞). 이 줄에 없거나 조합 중이면 -1
    int indent;                 // 글이 시작하는 가로 자리(점). 글머리표 자리는 indent - Indent::bullet
    bool bullet;                // 이 줄 앞에 글머리표를 그린다(항목의 첫 줄)
    bool selected = false;      // 고른 줄(Ctrl+A). 화면이 뒤집어 그린다
  };

  // width: 글 칸 폭(점), rows: 보이는 줄 수, maxChars: 글 길이 한도(단계 탭 포함)
  Editor(const Metrics& m, int width, int rows, size_t maxChars = 500000, Indent indent = Indent());

  // 파일 내용을 넣는다. 커서는 끝으로 간다. 고침 표시는 지운다.
  // 둘째 문단부터 앞의 탭(MAX_LEVEL 개까지)은 단계로 둔다. 그 밖의 탭은 빈칸 TAB_SPACES 개로 바꾼다.
  // 한도(maxChars)보다 길어 잘렸으면 false.
  bool load(const std::string& utf8);
  std::string utf8() const;
  // 첫 문단(제목). 조합 중인 글자는 빼고. limit 글자를 넘으면 앞 limit 글자만(화면 맨 위 줄용, 메모리를 아낀다)
  std::string title(size_t limit = (size_t)-1) const;

  // CoreInk 편집 하나(input::Command 값, 수정 키 MOD_* 비트).
  Action apply(const uint32_t* text, int textLen, uint8_t cmd, char shortcut, uint8_t modifiers,
               uint32_t preedit);

  int rows() const { return rows_; }
  int top() const { return top_; }
  int lineCount() const { return (int)lines_.size(); }
  int cursorLine() const;
  Row row(int screenRow) const;
  uint32_t rowSignature(int screenRow) const;

  size_t length() const { return text_.size(); }
  size_t cursor() const { return cursor_; }
  uint32_t preedit() const { return preedit_; }
  // Ctrl+A 로 글 전체를 골랐다. 다음 편집이 Backspace · Delete 면 모두 지우고, 다른 편집이면 풀린다.
  bool allSelected() const { return allSelected_; }
  bool modified() const { return modified_; }
  void markSaved() { modified_ = false; }
  bool full() const { return text_.size() >= maxChars_; }

 private:
  struct Line {
    size_t start, end;  // 보기(view) 자리 [start, end). 줄바꿈 글자와 단계 탭은 빼고
    bool wrapped;       // 줄바꿈 없이 폭 때문에 끊겼다
    int indent;         // 글이 시작하는 가로 자리(점)
    bool bullet;        // 항목의 첫 줄
  };
  // 구조 명령(단계 바꾸기 · 옮기기)은 글을 문단으로 나눠 고친 뒤 다시 잇는다
  struct Para {
    int level;
    std::vector<uint32_t> body;
  };

  void insert(const uint32_t* cps, int n);
  size_t paraStart(size_t pos) const;  // pos 가 든 문단의 첫 자리(탭 포함)
  size_t paraEnd(size_t pos) const;    // 그 문단의 끝(줄바꿈 자리 또는 글 끝)
  int levelAt(size_t paraStart) const; // 문단 앞 탭 수(제목은 0)
  int indentOf(int level, bool item) const;
  void enter();
  void backspace();
  void del();
  void split(std::vector<Para>* out, size_t* para, size_t* offset) const;
  void join(const std::vector<Para>& ps, size_t para, size_t offset);
  bool shiftLevel(int delta);  // Tab(+1) · Shift+Tab(-1). 바꿨으면 true
  bool moveItem(int delta);    // 위(-1) · 아래(+1). 옮겼으면 true
  void relayout();
  void ensureVisible();
  int lineOf(size_t viewIndex, bool affinityEnd) const;
  int xOf(const Line& l, size_t viewIndex) const;
  size_t indexAtX(int line, int x) const;
  void moveVertical(int delta);
  void setCursor(size_t c);
  uint32_t viewAt(size_t i) const;
  size_t viewSize() const { return text_.size() + (preedit_ ? 1 : 0); }
  size_t viewCursor() const { return cursor_ + (preedit_ ? 1 : 0); }

  const Metrics& m_;
  int width_;
  int rows_;
  size_t maxChars_;
  Indent indent_;
  std::vector<uint32_t> text_;
  size_t cursor_;
  uint32_t preedit_;
  bool affinityEnd_;  // 커서가 끊긴 줄 끝에 붙어 있다(End 키)
  int stickyX_;       // 위 · 아래로 움직일 때 지키는 가로 자리(-1 = 지금 자리)
  int top_;
  bool modified_;
  bool allSelected_;
  std::vector<Line> lines_;
};

}  // namespace editor
