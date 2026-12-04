#!/usr/bin/env python3
"""한글 11,172자를 모두 담은 흑백 그림 글꼴(HMF1)을 만든다.

PaperDIY 메모 화면용이다. M5GFX 의 efontKR 은 한글 2,350자뿐이라 따로 만든다.
원본 글꼴: Noto Sans CJK KR Medium(SIL Open Font License 1.1).

형식 HMF1(작은 끝 순서)
  머리 24바이트: "HMF1", u16 칸 높이, u16 기준선, u16 줄 간격, u16 범위 수,
                 u32 글리프 수, u32 대체 글리프 번호, u32 예약(0)
  범위 × 범위 수: u32 첫 코드, u32 개수, u32 첫 글리프 번호 (코드 순서)
  글리프 × 글리프 수: u32 비트맵 자리, u8 전진 폭, u8 비트맵 폭, u16 예약(0)
  비트맵: 글리프마다 칸 높이 × ceil(비트맵 폭/8) 바이트, 왼쪽 비트가 위(MSB)
"""
import argparse
import struct
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

FONT = str(Path.home() / "Library/Fonts/NotoSansCJKkr-Medium.otf")  # 맥의 사용자 글꼴 폴더
SIZE = 28          # 기본: 메모 본문(hmf28.bin). 상태 막대는 --size 20(hmf20.bin)
THRESHOLD = 128    # 회색을 이 값에서 흑/백으로 자른다
REPLACEMENT = 0x25A1  # □ (없는 글자 자리)

RANGES = {
    "ascii": [(0x0020, 0x007E)],
    "latin1": [(0x00A0, 0x00FF)],
    "punct": [(0x2010, 0x2027), (0x2030, 0x203B), (0x20A9, 0x20A9), (0x20AC, 0x20AC),
              (0x2190, 0x2193), (0x2460, 0x2473), (0x25A0, 0x25CF), (0x2605, 0x2606),
              (0x3000, 0x3011)],
    "jamo": [(0x3131, 0x318E)],
    "hangul": [(0xAC00, 0xD7A3)],
    "fullwidth": [(0xFF01, 0xFF5E)],
    # 시험용 작은 글꼴
    "hangul-sample": [(0xAC00, 0xAC03), (0xB611, 0xB611), (0xD7A3, 0xD7A3)],
}
DEFAULT = ["ascii", "latin1", "punct", "jamo", "hangul", "fullwidth"]


def merge(ranges):
    """겹치거나 붙은 범위를 합치고 코드 순서로 놓는다."""
    out = []
    for a, b in sorted(ranges):
        if out and a <= out[-1][1] + 1:
            out[-1] = (out[-1][0], max(out[-1][1], b))
        else:
            out.append((a, b))
    return out


def metrics(size):
    """글자 크기에서 (칸 높이, 기준선, 줄 간격). 28 → (35, 28, 40): 기준선 위 28, 아래 7."""
    return round(size * 1.25), size, round(size * 40 / 28)


def render(font, cp, cell_height, baseline):
    ch = chr(cp)
    advance = int(round(font.getlength(ch)))
    if cp == 0x3000:  # 전각 빈칸
        advance = int(round(font.getlength("가")))
    advance = max(1, min(advance, 255))
    left, top, right, bottom = font.getbbox(ch, anchor="ls")
    width = max(advance, min(right, advance + 4))  # 오른쪽으로 조금 넘는 잉크는 살린다
    width = max(1, min(width, 255))
    img = Image.new("L", (width, cell_height), 255)
    ImageDraw.Draw(img).text((0, baseline), ch, font=font, fill=0, anchor="ls")
    stride = (width + 7) // 8
    bits = bytearray(stride * cell_height)
    px = img.load()
    for y in range(cell_height):
        for x in range(width):
            if px[x, y] < THRESHOLD:
                bits[y * stride + x // 8] |= 0x80 >> (x % 8)
    return advance, width, bytes(bits)


def build(out_path, groups, font_path, size=SIZE):
    cell_height, baseline, line_height = metrics(size)
    font = ImageFont.truetype(font_path, size)
    ranges = []
    for g in groups:
        ranges += RANGES[g]
    ranges = merge(ranges + [(REPLACEMENT, REPLACEMENT)])

    table, glyphs, bitmaps = [], [], bytearray()
    for a, b in ranges:
        table.append((a, b - a + 1, len(glyphs)))
        for cp in range(a, b + 1):
            adv, w, bits = render(font, cp, cell_height, baseline)
            glyphs.append((len(bitmaps), adv, w))
            bitmaps += bits

    repl = None
    for first, count, base in table:
        if first <= REPLACEMENT < first + count:
            repl = base + REPLACEMENT - first
    head = b"HMF1" + struct.pack("<HHHHIII", cell_height, baseline, line_height, len(table),
                                 len(glyphs), repl, 0)
    body = b"".join(struct.pack("<III", *t) for t in table)
    body += b"".join(struct.pack("<IBBH", off, adv, w, 0) for off, adv, w in glyphs)
    data = head + body + bytes(bitmaps)
    Path(out_path).write_bytes(data)
    return len(glyphs), len(data)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out", required=True, help="만들 파일(.bin)")
    ap.add_argument("--groups", default=",".join(DEFAULT), help="넣을 범위 묶음, 쉼표로")
    ap.add_argument("--font", default=FONT)
    ap.add_argument("--size", type=int, default=SIZE, help="글자 크기(px). 기본 28")
    args = ap.parse_args()
    groups = [g for g in args.groups.split(",") if g]
    bad = [g for g in groups if g not in RANGES]
    if bad:
        sys.exit(f"모르는 묶음: {bad}")
    if not 8 <= args.size <= 64:
        sys.exit(f"글자 크기는 8~64: {args.size}")
    n, size = build(args.out, groups, args.font, args.size)
    print(f"{args.out}: 글리프 {n}개, {size:,}바이트")


if __name__ == "__main__":
    main()
