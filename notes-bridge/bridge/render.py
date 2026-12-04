"""메모 글 → 메모 앱 본문 HTML.

1. 첫 글 줄 = 제목(<h1>). 글이 비면 메모 이름(01 등)을 제목으로 쓴다.
2. 나머지 줄 = 글머리표 항목(<li>). 사용자가 친 "- " · "* " · "• " 는 뗀다.
3. 줄 앞의 탭 하나 또는 빈칸 둘 = 한 단계 아래 목록(다이널리스트 같은 꼴). 한 번에 한 단계씩만 내려간다.
4. 빈 줄은 목록을 끊는다(여러 개여도 한 번).
5. & < > " 는 바꿔 써서 글이 태그로 읽히지 않게 한다.
"""
import html
import re


def _esc(s):
    return html.escape(s, quote=True).replace("&#x27;", "'")


def _level(line):
    level, spaces, i = 0, 0, 0
    while i < len(line) and line[i] in " \t":
        if line[i] == "\t":
            level += 1
            spaces = 0
        else:
            spaces += 1
            if spaces == 2:
                level += 1
                spaces = 0
        i += 1
    return level, line[i:]


def _strip_bullet(s):
    for b in ("- ", "* ", "• "):
        if s.startswith(b):
            return s[len(b):]
    return s


_CONTROL = re.compile(r"[\x00-\x08\x0b\x0c\x0e-\x1f\x7f]")


def to_html(text, name):
    # 제어 글자(탭 · 줄바꿈 빼고)는 버린다. NUL 은 메모 앱 쪽 읽기에서 글을 자를 수 있다
    text = _CONTROL.sub("", text)
    name = _CONTROL.sub("", name)
    lines = text.replace("\r\n", "\n").replace("\r", "\n").split("\n")
    i = 0
    while i < len(lines) and not lines[i].strip():
        i += 1
    if i == len(lines):
        return "<h1>%s</h1>" % _esc(name)
    out = ["<h1>%s</h1>" % _esc(lines[i].strip())]
    depth = -1         # 열린 <ul> 단계(-1 = 없음)
    gap = False        # 앞에 빈 줄이 있었다
    for raw in lines[i + 1:]:
        if not raw.strip():
            gap = True
            continue
        if gap and depth >= 0:
            out.append("</ul>" * (depth + 1))
            out.append("<div><br></div>")
            depth = -1
        gap = False
        level, body = _level(raw.rstrip())
        want = min(level, depth + 1)
        if depth < 0:
            out.append("<ul>")
            depth = 0
            want = min(level, 1) if level > 0 else 0
        while depth < want:
            out.append("<ul>")
            depth += 1
        while depth > want:
            out.append("</ul>")
            depth -= 1
        out.append("<li>%s</li>" % _esc(_strip_bullet(body)))
    if depth >= 0:
        out.append("</ul>" * (depth + 1))
    return "".join(out)
