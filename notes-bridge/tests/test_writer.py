"""notes_writer 시험: osascript 대신 가짜 실행기로 메모 앱 쓰기를 본다."""
import json
import os
import stat
import tempfile
import unittest

from bridge.notes_writer import NotesError, NotesWriter


class FakeRunner:
    """osascript 흉내: 메모 id 를 돌려준다. 지워진 메모는 새 id 를 준다."""

    def __init__(self):
        self.calls = []
        self.deleted = set()
        self.fail = None
        self.next_id = 1

    def __call__(self, args, timeout):
        folder, note_id, html_path = args[-3], args[-2], args[-1]
        with open(html_path, encoding="utf-8") as f:
            html = f.read()
        self.calls.append((folder, note_id, html))
        if self.fail:
            return 1, "", self.fail
        if note_id and note_id not in self.deleted:
            return 0, note_id + "\n", ""
        nid = "x-coredata://n/%d" % self.next_id
        self.next_id += 1
        return 0, nid + "\n", ""


class WriterTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()
        self.runner = FakeRunner()
        self.w = NotesWriter(self.dir, folder="PaperDeck", runner=self.runner)

    def state(self):
        with open(os.path.join(self.dir, "notes.json"), encoding="utf-8") as f:
            return json.load(f)

    def test_new_then_update(self):
        self.assertEqual(self.w.put(1, "<h1>가</h1>"), "x-coredata://n/1")
        self.assertEqual(self.runner.calls[0][:2], ("PaperDeck", ""))
        self.assertEqual(self.runner.calls[0][2], "<h1>가</h1>")
        self.assertEqual(self.w.put(1, "<h1>나</h1>"), "x-coredata://n/1", "같은 메모를 고친다")
        self.assertEqual(self.runner.calls[1][1], "x-coredata://n/1")
        self.assertEqual(self.w.put(2, "<h1>다</h1>"), "x-coredata://n/2")
        self.assertEqual(self.state()["notes"]["1"]["id"], "x-coredata://n/1")
        self.assertEqual(self.state()["notes"]["2"]["id"], "x-coredata://n/2")

    def test_deleted_note_recreated(self):
        self.w.put(1, "<h1>가</h1>")
        self.runner.deleted.add("x-coredata://n/1")
        self.assertEqual(self.w.put(1, "<h1>나</h1>"), "x-coredata://n/2")
        self.assertEqual(self.state()["notes"]["1"]["id"], "x-coredata://n/2")

    def test_failure_raises_and_keeps_state(self):
        self.w.put(1, "<h1>가</h1>")
        self.runner.fail = "execution error: Not authorized to send Apple events to Notes. (-1743)"
        with self.assertRaises(NotesError) as cm:
            self.w.put(1, "<h1>나</h1>")
        self.assertIn("허락", str(cm.exception))
        self.assertEqual(self.state()["notes"]["1"]["id"], "x-coredata://n/1")

    def test_no_text_left_behind(self):
        self.w.put(1, "<h1>비밀 글</h1>")
        for root, _, files in os.walk(self.dir):
            for name in files:
                with open(os.path.join(root, name), encoding="utf-8", errors="replace") as f:
                    self.assertNotIn("비밀 글", f.read(), name)

    def test_state_private(self):
        self.w.put(1, "<h1>가</h1>")
        mode = stat.S_IMODE(os.stat(os.path.join(self.dir, "notes.json")).st_mode)
        self.assertEqual(mode, 0o600)

    def test_broken_state_starts_fresh(self):
        with open(os.path.join(self.dir, "notes.json"), "w") as f:
            f.write("{깨짐")
        w = NotesWriter(self.dir, folder="PaperDeck", runner=self.runner)
        self.assertEqual(w.put(1, "<h1>가</h1>"), "x-coredata://n/1")

    def test_bad_id_output(self):
        self.runner.fail = None
        w = NotesWriter(self.dir, folder="PaperDeck", runner=lambda args, timeout: (0, "\n", ""))
        with self.assertRaises(NotesError):
            w.put(1, "<h1>가</h1>")


    def test_temp_write_failure_is_notes_error(self):
        os.chmod(self.dir, 0o500)
        try:
            with self.assertRaises(NotesError):
                self.w.put(3, "<h1>다</h1>")
            self.assertEqual(len(self.runner.calls), 0, "본문을 못 쓰면 메모 앱을 부르지 않는다")
        finally:
            os.chmod(self.dir, 0o700)

    def test_state_save_failure_after_put(self):
        def broken_save():
            raise OSError("디스크 가득")
        self.w._save = broken_save
        nid = self.w.put(4, "<h1>라</h1>")
        self.assertEqual(self.w.state["notes"]["4"]["id"], nid)
        self.assertEqual(self.w.put(4, "<h1>마</h1>"), nid, "같은 메모를 고친다(중복 없음)")


if __name__ == "__main__":
    unittest.main()
