"""주고받는 꼴(v1): 한 번 쓰는 수(nonce), HMAC-SHA256 서명, 메모 본문 읽기.

서명 = HMAC-SHA256(열쇠, nonce + "\\n" + 본문)의 16진 소문자 64자.
기기(PaperDIY, mbedTLS)도 같은 꼴로 만든다.
"""
import collections
import hashlib
import hmac
import json
import re
import secrets

NONCE_TTL_S = 60.0         # nonce 를 이만큼 안에 써야 한다
NONCE_MAX = 64             # 동시에 기억하는 nonce 수. 넘으면 가장 오래된 것을 버린다
MAX_BODY = 2 * 1024 * 1024  # 본문 한도(메모 50만 자 × 3바이트 + 여유)
MAX_NUMBER = 999999
MAX_NAME = 64

_HEX64 = re.compile(r"^[0-9a-f]{64}$")

Memo = collections.namedtuple("Memo", "n name text")


class NonceBook:
    """challenge 로 내준 nonce 를 기억한다. 한 번만, NONCE_TTL_S 안에만 쓸 수 있다."""

    def __init__(self):
        self._issued = collections.OrderedDict()  # nonce → 내준 시각

    def issue(self, now):
        n = secrets.token_hex(16)
        self._issued[n] = now
        while len(self._issued) > NONCE_MAX:
            self._issued.popitem(last=False)
        return n

    def take(self, nonce, now):
        at = self._issued.pop(nonce, None)
        return at is not None and now - at <= NONCE_TTL_S


def sign(key, nonce, body):
    return hmac.new(key, nonce.encode("ascii") + b"\n" + body, hashlib.sha256).hexdigest()


def verify(key, nonce, body, sig):
    if not isinstance(sig, str) or not _HEX64.match(sig):
        return False
    try:
        want = sign(key, nonce, body)
    except UnicodeEncodeError:
        return False
    return hmac.compare_digest(want, sig)


def parse_memo(body):
    """본문(JSON, UTF-8) → Memo. 꼴이 틀리면 ValueError."""
    try:
        d = json.loads(body.decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError) as e:
        raise ValueError("JSON 이 아니다") from e
    if not isinstance(d, dict):
        raise ValueError("객체가 아니다")
    n, name, text = d.get("n"), d.get("name"), d.get("text")
    if isinstance(n, bool) or not isinstance(n, int) or not 1 <= n <= MAX_NUMBER:
        raise ValueError("번호가 틀렸다")
    if not isinstance(name, str) or len(name) > MAX_NAME:
        raise ValueError("이름이 틀렸다")
    if not isinstance(text, str):
        raise ValueError("글이 없다")
    return Memo(n, name, text)
