#!/usr/bin/env python3
"""EPUB 을 X4 책 묶음용 글로 푼다(표준 라이브러리만 쓴다).

쓰는 법: python3 -I tools/epub2txt.py 책.epub 나올.txt

나온 글의 꼴(tools/bookpack 이 읽는다):
  첫 줄   책 제목(dc:title, 없으면 파일 이름)
  그 뒤   문단 하나에 한 줄. h1 · h2 는 "# " 를 붙인다(새 쪽에서 시작).
그림 · 표 · 각주 연결은 버린다. 글자만 남긴다.
"""
import html.parser
import posixpath
import re
import sys
import xml.etree.ElementTree as ET
import zipfile

BLOCKS = {"p", "div", "li", "blockquote", "pre", "tr", "dt", "dd"}
HEADINGS = {"h1", "h2", "h3"}
SKIP = {"script", "style", "head", "title"}


class Paras(html.parser.HTMLParser):
    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.paras = []
        self.buf = []
        self.heading = False
        self.skip = 0

    def flush(self):
        text = re.sub(r"\s+", " ", "".join(self.buf)).strip()
        if text:
            self.paras.append(("# " + text) if self.heading else text)
        self.buf = []
        self.heading = False

    def handle_starttag(self, tag, attrs):
        if tag in SKIP:
            self.skip += 1
        elif tag in BLOCKS or tag in HEADINGS:
            self.flush()
            self.heading = tag in HEADINGS
        elif tag == "br":
            self.buf.append(" ")

    def handle_endtag(self, tag):
        if tag in SKIP:
            self.skip = max(0, self.skip - 1)
        elif tag in BLOCKS or tag in HEADINGS:
            self.flush()

    def handle_data(self, data):
        if not self.skip:
            self.buf.append(data)

    def close(self):
        super().close()
        self.flush()


def spine(z):
    """container.xml → opf → spine 순서의 xhtml 경로와 제목."""
    ns = {"c": "urn:oasis:names:tc:opendocument:xmlns:container",
          "opf": "http://www.idpf.org/2007/opf",
          "dc": "http://purl.org/dc/elements/1.1/"}
    root = ET.fromstring(z.read("META-INF/container.xml"))
    opf_path = root.find(".//c:rootfile", ns).get("full-path")
    opf = ET.fromstring(z.read(opf_path))
    base = posixpath.dirname(opf_path)
    title_el = opf.find(".//dc:title", ns)
    title = title_el.text.strip() if title_el is not None and title_el.text else ""
    items = {i.get("id"): i for i in opf.find("opf:manifest", ns)}
    paths = []
    for ref in opf.find("opf:spine", ns):
        item = items.get(ref.get("idref"))
        if item is None or "nav" in (item.get("properties") or ""):
            continue
        if "html" not in (item.get("media-type") or ""):
            continue
        paths.append(posixpath.normpath(posixpath.join(base, item.get("href"))))
    return title, paths


def main():
    if len(sys.argv) != 3:
        sys.exit("쓰는 법: python3 -I tools/epub2txt.py 책.epub 나올.txt")
    src, dst = sys.argv[1], sys.argv[2]
    with zipfile.ZipFile(src) as z:
        title, paths = spine(z)
        paras = []
        for p in paths:
            parser = Paras()
            parser.feed(z.read(p).decode("utf-8", "replace"))
            parser.close()
            paras.extend(parser.paras)
    if not title:
        title = posixpath.splitext(posixpath.basename(src))[0]
    with open(dst, "w", encoding="utf-8") as f:
        f.write(title.replace("\n", " ") + "\n")
        for para in paras:
            f.write(para + "\n")
    print(f"{title}: 문단 {len(paras)}개, 장 {sum(p.startswith('# ') for p in paras)}개")


if __name__ == "__main__":
    main()
