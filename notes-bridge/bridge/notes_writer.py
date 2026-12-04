"""메모 앱 쓰기: osascript 로 notes.applescript 를 부른다.

- 번호 → 메모 id 를 state/notes.json(0600)에 적는다. 메모 글은 적지 않는다.
- 본문 HTML 은 0600 임시 파일로 넘기고 곧바로 지운다(인자 길이 한도를 피하려고).
- 처음 부를 때 맥 화면에 메모 앱 제어 허락 창이 뜬다. 누르기 전에는 NotesError.
"""
import json
import logging
import os
import re
import secrets
import subprocess
import time

SCRIPT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "notes.applescript")
OSASCRIPT = "/usr/bin/osascript"
TIMEOUT_S = 30
log = logging.getLogger("notes-bridge")


class NotesError(Exception):
    pass


def _run_osascript(args, timeout):
    p = subprocess.run([OSASCRIPT] + args, capture_output=True, text=True, timeout=timeout)
    return p.returncode, p.stdout, p.stderr


def _reason(stderr):
    # 오류 글에 메모 글이 섞일 수 있어 번호만 남긴다
    if "-1743" in stderr or "Not authorized" in stderr:
        return "메모 앱 허락이 없다(맥 화면에서 허락을 누른다)"
    m = re.search(r"\((-?\d+)\)\s*$", stderr.strip())
    return "메모 앱 쓰기 실패(오류 %s)" % (m.group(1) if m else "번호 모름")


class NotesWriter:
    def __init__(self, state_dir, folder="PaperDeck", runner=None):
        self.state_dir = state_dir
        self.folder = folder
        self.runner = runner or _run_osascript
        os.makedirs(state_dir, mode=0o700, exist_ok=True)
        self.path = os.path.join(state_dir, "notes.json")
        self.state = self._load()

    def _load(self):
        try:
            with open(self.path, encoding="utf-8") as f:
                d = json.load(f)
            if isinstance(d, dict) and isinstance(d.get("notes"), dict):
                return d
        except (OSError, ValueError):
            pass
        return {"notes": {}}

    def _save(self):
        tmp = self.path + ".tmp"
        fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            json.dump(self.state, f, ensure_ascii=False, indent=1)
        os.chmod(tmp, 0o600)
        os.replace(tmp, self.path)

    def put(self, n, html):
        """메모 n 을 넣거나 고친다. 메모 id 를 돌려준다. 실패하면 NotesError(적어 둔 id 는 그대로)."""
        key = str(n)
        old = self.state["notes"].get(key, {}).get("id", "")
        tmp = os.path.join(self.state_dir, "body-%s.html" % secrets.token_hex(6))
        try:
            fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        except OSError as e:
            raise NotesError("본문 임시 파일을 만들지 못했다(%s)" % e.strerror)
        try:
            try:
                with os.fdopen(fd, "w", encoding="utf-8") as f:
                    f.write(html)
            except OSError as e:
                raise NotesError("본문 임시 파일을 쓰지 못했다(%s)" % e.strerror)
            try:
                code, out, err = self.runner([SCRIPT, self.folder, old, tmp], TIMEOUT_S)
            except subprocess.TimeoutExpired:
                # 메모 앱이 그사이 메모를 만들었을 수 있다(다음 보내기에서 같은 번호가 하나 더 생길 수 있음)
                raise NotesError("메모 앱이 %d초 동안 답하지 않았다(메모 %s 가 겹칠 수 있음)" % (TIMEOUT_S, key))
        finally:
            try:
                os.remove(tmp)
            except OSError:
                pass
        if code != 0:
            raise NotesError(_reason(err))
        new = out.strip()
        if not new or any(c.isspace() for c in new):
            raise NotesError("메모 앱이 메모 id 를 돌려주지 않았다")
        self.state["notes"][key] = {"id": new, "size": len(html.encode("utf-8")),
                                    "at": time.strftime("%Y-%m-%dT%H:%M:%S")}
        try:
            self._save()
        except OSError as e:
            # 메모는 들어갔다. id 는 이 프로세스가 기억하므로 다음 보내기도 같은 메모를 고친다.
            # 다시 띄우기 전에 파일에 적지 못하면 그 번호는 새 메모로 하나 더 생길 수 있다.
            log.warning("번호 %s 의 메모 id 를 적지 못했다(%s)", key, e.strerror)
        return new
