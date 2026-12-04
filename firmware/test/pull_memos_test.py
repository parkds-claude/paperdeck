#!/usr/bin/env python3
"""tools/pull_memos.py 시험. littlefs-python 이 있어야 한다(없으면 건너뛴다).

펌웨어와 같은 LittleFS 설정으로 가짜 플래시(칸 표 + 메모 칸)를 만들고 --image 로 꺼낸다.
사용: python3 test/pull_memos_test.py
"""
import os
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
TOOL = HERE.parent / "tools/pull_memos.py"
sys.path.insert(0, str(TOOL.parent))

try:
    from littlefs import LittleFS
    import pull_memos as pm
except ImportError:
    print("SKIP: littlefs-python 이 없다(pip install littlefs-python)")
    sys.exit(0)

STORE_OFF, STORE_SIZE = 0x610000, 0x9F0000  # partitions.csv 와 같다
MEMOS = {
    "01_회의록.txt": "회의록\n오늘 정한 것\n".encode(),
    "02_Draft.txt": ("Think. Write.\n" * 500).encode(),  # 블록 여러 개
    "03_빈글.txt": b"",
}


def entry(name, typ, sub, off, size):
    return b"\xaa\x50" + bytes([typ, sub]) + struct.pack("<II", off, size) + name.encode().ljust(16, b"\0") + b"\0" * 4


def make_flash(books_sub=0x40, with_storage=True):
    fs = LittleFS(block_count=STORE_SIZE // pm.BLOCK, **pm.LFS)
    fs.mkdir("/memo")
    for name, data in MEMOS.items():
        with fs.open(f"/memo/{name}", "wb") as f:
            f.write(data)
    fs.setattr("/memo/01_회의록.txt", "t", struct.pack("<q", 1_764_806_400))  # 2025-12-04
    fs.setattr("/memo/02_Draft.txt", "t", struct.pack("<q", 10))  # 시계를 맞추기 전
    with fs.open("/memo/.tmp", "wb") as f:  # .txt 가 아닌 것은 꺼내지 않는다
        f.write(b"x")
    table = entry("nvs", 1, 2, 0x9000, 0x6000) + entry("books", 1, books_sub, 0x510000, 0x100000)
    if with_storage:
        table += entry("storage", 1, 0x82, STORE_OFF, STORE_SIZE)
    flash = bytearray(b"\xff" * (STORE_OFF + STORE_SIZE))
    flash[pm.PT_OFFSET:pm.PT_OFFSET + len(table)] = table
    flash[STORE_OFF:] = fs.context.buffer
    return bytes(flash)


class PullTest(unittest.TestCase):
    def run_tool(self, flash):
        with tempfile.TemporaryDirectory() as tmp:
            img = Path(tmp) / "flash.bin"
            img.write_bytes(flash)
            out = Path(tmp) / "out"
            r = subprocess.run([sys.executable, str(TOOL), "--image", str(img), "-o", str(out)],
                               capture_output=True, text=True)
            files = {p.name: (p.read_bytes(), os.stat(p).st_mtime) for p in out.glob("*")} if out.exists() else {}
            return r, files

    def test_pulls_all_txt(self):
        r, files = self.run_tool(make_flash())
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(sorted(files), sorted(MEMOS))
        for name, data in MEMOS.items():
            self.assertEqual(files[name][0], data, name)

    def test_keeps_saved_time(self):
        _, files = self.run_tool(make_flash())
        self.assertEqual(int(files["01_회의록.txt"][1]), 1_764_806_400)
        self.assertNotEqual(int(files["02_Draft.txt"][1]), 10)  # 시계 전 값은 쓰지 않는다

    def test_reads_only_needed_blocks(self):
        flash = make_flash()
        src = pm.Image.__new__(pm.Image)
        src.data, src.read_count = flash, 0
        base, size = pm.check_paperdeck(pm.partitions(src.read(pm.PT_OFFSET, pm.PT_SIZE)))
        with tempfile.TemporaryDirectory() as tmp:
            pm.pull(src, base, size, Path(tmp))
        self.assertLess(src.read_count, 200 * 1024)  # 10MB 칸 가운데 조금만

    def test_refuses_other_devices(self):
        r, _ = self.run_tool(make_flash(books_sub=0x99))
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("does not look like a PAPERDECK", r.stderr)
        r, _ = self.run_tool(make_flash(with_storage=False))
        self.assertNotEqual(r.returncode, 0)


if __name__ == "__main__":
    unittest.main(verbosity=1)
