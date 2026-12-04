#!/usr/bin/env python3
"""X4 잠 화면 그림(800×480 흑백 1비트)을 만든다. 사용: python3 tools/make_off_screen.py [--preview]

2026-12-04 사용자가 고른 시안 D-2(시안 3종과 고른 과정: notes/2026-12-04-cover-drafts/).
- 왼쪽 검은 판: PAPER / DECK(크게), 종이덱(작게), Think. Write. Nothing else., 단축키 넷.
- 가운데: 45도 망점으로 검정이 흰 종이로 풀린다.
- 오른쪽: X4 앞 단추 넷의 설명. 단추는 이 그림의 오른쪽 끝이다(사용자 확인).
  위부터 오른쪽(77) · 왼쪽(182) · Confirm(297) · Back(402). SUMI 단추 안내 자리에서 셈했다.
맨 아래 34점(상태 막대 자리)은 비워 둔다. 기기가 검정 막대에 안내 글(main.cpp sleepNow)을 쓴다.
--preview 는 그 막대와 글까지 그린 off-preview.png 도 낸다.

글꼴(모두 OFL): Pretendard(Black · Bold · Medium · Regular), JetBrains Mono(Regular · Bold).
FONT_DIRS 에서 찾는다. 환경 변수 PAPERDECK_FONTS 로 폴더를 더할 수 있다.
형식: 줄마다 100바이트, 왼쪽 비트가 MSB, 1 = 검정. main/art/off.bin 과 미리보기 off.png 를 낸다.
"""
import os
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

W, H, BAR_TOP = 800, 480, 446  # view::BAR_TOP
ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "main/art"
FONT_DIRS = [p for p in [os.environ.get("PAPERDECK_FONTS"),
                         str(Path.home() / "Library/Fonts"),
                         str(Path.home() / ".claude/skills/canvas-design/canvas-fonts")] if p]
CAPTION = "Saved · Press power to wake"  # 미리보기용. 기기 글은 main.cpp sleepNow

BLACK, WHITE = 0, 1
EDGE, FADE_END = 430, 578  # 검은 판 오른쪽 끝, 망점이 다 풀리는 곳
X0 = 38                    # 왼쪽 여백
X1 = EDGE - 38             # 검은 판 안 글의 오른쪽 끝
TITLE_TOP, RULE_Y = 60, 296  # 제목 칸: 위 괘선과 단축키 위 괘선 사이

TITLE_KO = "종이덱"
TAGLINE = "Think. Write. Nothing else."  # 2026-12-04 사용자: 한글 메모장보다 집중해 쓰는 기기
META = "XTEINK X4  /  BLE KEYBOARD  /  OPEN SOURCE"
KEYS = [("S", "Save"), ("N", "New memo"), ("R", "Refresh screen"), ("W", "Send to Notes")]
BUTTONS = [
    (77, "Next memo", ""),
    (182, "Prev memo", ""),
    (297, "Save · Refresh", "Hold 2s: Pair keyboard"),
    (402, "Read books", ""),
]


def font(name, size):
    for d in FONT_DIRS:
        p = Path(d) / name
        if p.exists():
            return ImageFont.truetype(str(p), size)
    raise SystemExit(f"글꼴 {name} 을 찾지 못했다. PAPERDECK_FONTS 에 폴더를 준다.")


def pre(weight, size):
    return font(f"Pretendard-{weight}.otf", size)


def mono(weight, size):
    return font(f"JetBrainsMono-{weight}.ttf", size)


def base_of(f, cy):
    """소문자 x 의 가운데가 cy 에 오는 기준선."""
    return round(cy - f.getbbox("x", anchor="ls")[1] / 2)


def on_base(d, x, base, text, f, fill=BLACK, anchor="ls"):
    d.text((x, base), text, font=f, fill=fill, anchor=anchor)
    return d.textbbox((x, base), text, font=f, anchor=anchor)


def tracked(d, xl, cy, text, f, track, fill):
    b = f.getbbox("H")
    y = round(cy - (b[1] + b[3]) / 2)
    x = xl
    for ch in text:
        d.text((x, y), ch, font=f, fill=fill)
        x += f.getlength(ch) + track


def fit_black(text, width):
    """잉크 폭이 width 를 넘지 않는 가장 큰 Pretendard Black."""
    for size in range(160, 20, -1):
        f = pre("Black", size)
        b = f.getbbox(text, anchor="ls")
        if b[2] - b[0] <= width:
            return f
    raise SystemExit("제목이 들어가지 않는다")


def draw_field(d):
    """검은 판과 45도 망점."""
    d.rectangle([0, 0, EDGE, H], fill=BLACK)
    P = 12
    for j in range(-1, int(H / (P / 2)) + 2):
        y = j * P / 2
        off = (j % 2) * P / 2
        i = 0
        while True:
            x = EDGE - P + i * P + off
            i += 1
            if x > FADE_END + P:
                break
            t = min(1.0, max(0.0, (x - EDGE) / (FADE_END - EDGE)))
            r = (1 - t) ** 1.15 * P * 0.72
            if r >= 0.9:
                d.ellipse([x - r, y - r, x + r, y + r], fill=BLACK)


def draw_title(d):
    """PAPER / DECK 두 줄, 아래에 종이덱(작게)과 문구. 제목 칸 높이에 맞게 제목 크기를 줄인다."""
    ko, tag = pre("Bold", 24), pre("Medium", 25)
    ko_h = -ko.getbbox("종", anchor="ls")[1]
    tag_h = -tag.getbbox("T", anchor="ls")[1]
    g1, g2 = 24, 26
    width = X1 - X0
    while True:
        big = fit_black("PAPER", width)
        cap = -big.getbbox("H", anchor="ls")[1]
        lead = round(cap * 0.2)
        block = cap + lead + cap + g1 + ko_h + g2 + tag_h
        if block <= RULE_Y - TITLE_TOP - 60:
            break
        width -= 4
    b1 = round(TITLE_TOP + (RULE_Y - TITLE_TOP - block) / 2 + cap)
    b2 = b1 + lead + cap
    for text, base in (("PAPER", b1), ("DECK", b2)):
        on_base(d, X0 - big.getbbox(text, anchor="ls")[0], base, text, big, WHITE)
    b3 = b2 + g1 + ko_h
    on_base(d, X0, b3, TITLE_KO, ko, WHITE)
    on_base(d, X0, b3 + g2 + tag_h, TAGLINE, tag, WHITE)


def draw_left(d):
    tracked(d, X0, 44, META, mono("Regular", 11), 1.2, WHITE)
    d.line([X0, TITLE_TOP, X1, TITLE_TOP], fill=WHITE, width=1)
    draw_title(d)
    d.line([X0, RULE_Y, X1, RULE_Y], fill=WHITE, width=1)
    key, lab = mono("Bold", 15), pre("Medium", 18)
    for i, (k, name) in enumerate(KEYS):
        base = base_of(lab, RULE_Y + 22 + i * 30)
        on_base(d, X0, base, f"Ctrl+{k}", key, WHITE)
        on_base(d, X0 + 96, base, name, lab, WHITE)


def draw_buttons(d):
    num, lab, sub = mono("Regular", 12), pre("Bold", 21), pre("Regular", 14)
    for n, (cy, text, small_text) in enumerate(BUTTONS, 1):
        d.rectangle([W - 6, cy - 24, W - 1, cy + 24], fill=BLACK)  # 단추 자리
        base = base_of(lab, cy - 11 if small_text else cy)
        b = on_base(d, W - 22, base, text, lab, anchor="rs")
        if b[0] < FADE_END:
            raise SystemExit(f"단추 글이 망점에 닿는다({text})")
        on_base(d, b[0] - 12, base, f"0{n}", num, anchor="rs")
        if small_text:
            sb = on_base(d, W - 22, base_of(sub, cy + 14), small_text, sub, anchor="rs")
            if sb[0] < FADE_END:
                raise SystemExit(f"단추 글이 망점에 닿는다({small_text})")


def draw():
    img = Image.new("1", (W, H), WHITE)
    d = ImageDraw.Draw(img)
    draw_field(d)
    draw_left(d)
    draw_buttons(d)
    d.rectangle([0, BAR_TOP, W, H], fill=WHITE)  # 막대 자리는 비운다(기기가 칠한다)
    return img


def main():
    img = draw()
    OUT.mkdir(parents=True, exist_ok=True)
    img.save(OUT / "off.png")
    px = img.load()
    stride = W // 8
    bits = bytearray(stride * H)
    for y in range(H):
        for x in range(W):
            if px[x, y] == BLACK:
                bits[y * stride + x // 8] |= 0x80 >> (x % 8)
    (OUT / "off.bin").write_bytes(bytes(bits))
    print(f"{OUT / 'off.bin'}: {len(bits):,}바이트")
    if "--preview" in sys.argv:
        pv = img.copy()
        d = ImageDraw.Draw(pv)
        d.rectangle([0, BAR_TOP, W, H], fill=BLACK)
        f = font("Pretendard-Medium.otf", 16)
        d.text((W / 2, BAR_TOP + (H - BAR_TOP) / 2), CAPTION, font=f, fill=WHITE, anchor="mm")
        pv.save(OUT / "off-preview.png")
        print(OUT / "off-preview.png")


if __name__ == "__main__":
    main()
