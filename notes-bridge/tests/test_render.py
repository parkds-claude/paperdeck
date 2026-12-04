"""render 시험: 메모 글 → 메모 앱 HTML(제목 + 글머리표, 들여쓰기는 아래 단계)."""
import unittest

from bridge.render import to_html


class RenderTest(unittest.TestCase):
    def test_title_and_items(self):
        self.assertEqual(to_html("장보기\n우유\n달걀", "01_장보기"),
                         "<h1>장보기</h1><ul><li>우유</li><li>달걀</li></ul>")

    def test_only_title(self):
        self.assertEqual(to_html("한 줄", "01_한"), "<h1>한 줄</h1>")

    def test_empty_uses_name(self):
        self.assertEqual(to_html("", "03"), "<h1>03</h1>")
        self.assertEqual(to_html("\n\n  \n", "03"), "<h1>03</h1>")

    def test_leading_blank_lines(self):
        self.assertEqual(to_html("\n\n제목\n하나", "01_제목"), "<h1>제목</h1><ul><li>하나</li></ul>")

    def test_escape(self):
        self.assertEqual(to_html("<b>&\"\n<script>x</script>", "01_b"),
                         "<h1>&lt;b&gt;&amp;&quot;</h1><ul><li>&lt;script&gt;x&lt;/script&gt;</li></ul>")

    def test_blank_line_splits_lists(self):
        self.assertEqual(to_html("제목\n가\n\n나", "01"),
                         "<h1>제목</h1><ul><li>가</li></ul><div><br></div><ul><li>나</li></ul>")

    def test_many_blank_lines_once(self):
        self.assertEqual(to_html("제목\n가\n\n\n\n나\n\n", "01"),
                         "<h1>제목</h1><ul><li>가</li></ul><div><br></div><ul><li>나</li></ul>")

    def test_indent_nests(self):
        # 탭 하나 또는 빈칸 둘 = 한 단계 아래
        self.assertEqual(to_html("제목\n가\n\t나\n    다\n라", "01"),
                         "<h1>제목</h1><ul><li>가</li><ul><li>나</li><ul><li>다</li></ul></ul><li>라</li></ul>")

    def test_indent_jump_is_one_level(self):
        # 첫 항목이 깊어도, 두 단계를 한 번에 내려가도 한 단계씩만 내려간다
        self.assertEqual(to_html("제목\n\t\t가\n나", "01"),
                         "<h1>제목</h1><ul><ul><li>가</li></ul><li>나</li></ul>")

    def test_strip_typed_bullets(self):
        self.assertEqual(to_html("제목\n- 가\n* 나\n• 다\n-라", "01"),
                         "<h1>제목</h1><ul><li>가</li><li>나</li><li>다</li><li>-라</li></ul>")

    def test_control_chars_removed(self):
        h = to_html("가\x00나\n- 다\x07라\x1b", "01")
        self.assertNotRegex(h, "[\x00-\x08\x0b\x0c\x0e-\x1f\x7f]")
        self.assertIn("가나", h)
        self.assertIn("다라", h)

    def test_title_trimmed_and_crlf(self):
        self.assertEqual(to_html("  제목  \r\n가\r\n", "01"), "<h1>제목</h1><ul><li>가</li></ul>")


if __name__ == "__main__":
    unittest.main()
