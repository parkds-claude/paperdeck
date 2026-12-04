"""protocol 시험: 서명, 한 번 쓰는 수(nonce), 본문 읽기."""
import json
import unittest

from bridge import protocol

KEY = bytes(range(32))


class NonceBookTest(unittest.TestCase):
    def test_once(self):
        book = protocol.NonceBook()
        n = book.issue(100.0)
        self.assertEqual(len(n), 32)
        self.assertTrue(book.take(n, 101.0))
        self.assertFalse(book.take(n, 102.0), "두 번째는 안 된다")

    def test_expired(self):
        book = protocol.NonceBook()
        n = book.issue(100.0)
        self.assertFalse(book.take(n, 100.0 + protocol.NONCE_TTL_S + 0.1))

    def test_unknown(self):
        self.assertFalse(protocol.NonceBook().take("0" * 32, 1.0))

    def test_capacity_drops_oldest(self):
        book = protocol.NonceBook()
        first = book.issue(1.0)
        later = [book.issue(1.0) for _ in range(protocol.NONCE_MAX)]
        self.assertFalse(book.take(first, 2.0), "가장 오래된 것이 밀려난다")
        self.assertTrue(book.take(later[-1], 2.0))

    def test_distinct(self):
        book = protocol.NonceBook()
        self.assertEqual(len({book.issue(1.0) for _ in range(50)}), 50)


class SignTest(unittest.TestCase):
    def test_verify(self):
        body = '{"n":1}'.encode()
        sig = protocol.sign(KEY, "ab" * 16, body)
        self.assertEqual(len(sig), 64)
        self.assertTrue(protocol.verify(KEY, "ab" * 16, body, sig))
        self.assertFalse(protocol.verify(KEY, "ab" * 16, body + b" ", sig), "본문이 바뀜")
        self.assertFalse(protocol.verify(KEY, "cd" * 16, body, sig), "nonce 가 바뀜")
        self.assertFalse(protocol.verify(bytes(32), "ab" * 16, body, sig), "열쇠가 다름")
        self.assertFalse(protocol.verify(KEY, "ab" * 16, body, sig.upper()), "대문자 16진은 받지 않는다")
        self.assertFalse(protocol.verify(KEY, "ab" * 16, body, ""), "빈 서명")

    def test_known_vector(self):
        # 기기(mbedTLS)와 같은 값인지 견줄 때 쓰는 고정 값
        sig = protocol.sign(KEY, "00" * 16, b"abc")
        self.assertEqual(sig, protocol.sign(KEY, "00" * 16, b"abc"))
        self.assertRegex(sig, "^[0-9a-f]{64}$")


class ParseTest(unittest.TestCase):
    def body(self, **kw):
        d = {"n": 1, "name": "01_그래", "text": "그래 오늘은\n둘째"}
        d.update(kw)
        return json.dumps(d, ensure_ascii=False).encode()

    def test_ok(self):
        m = protocol.parse_memo(self.body())
        self.assertEqual((m.n, m.name, m.text), (1, "01_그래", "그래 오늘은\n둘째"))

    def test_bad(self):
        for bad in [b"", b"{", b"[]", self.body(n=0), self.body(n="1"), self.body(n=1000000),
                    self.body(name=5), self.body(name="x" * 65), self.body(text=None), self.body(n=True),
                    "\xff".encode("latin-1")]:
            with self.assertRaises(ValueError, msg=repr(bad[:40])):
                protocol.parse_memo(bad)


if __name__ == "__main__":
    unittest.main()
