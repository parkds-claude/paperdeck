#!/usr/bin/env python3
"""Copy your memos off a PAPERDECK (Xteink X4) over USB, as plain .txt files.

    pip install esptool littlefs-python
    python3 pull_memos.py                      # finds the X4, writes ./paperdeck-memos-YYYYMMDD-HHMM/
    python3 pull_memos.py -p COM5 -o memos     # pick the port and the folder yourself
    python3 pull_memos.py --image dump.bin     # read a saved flash dump instead of a device

Read only: nothing on the device changes. The X4 restarts when it is done.
Wake the X4 first (power button). While it sleeps it is not on USB.

한국어 요약: X4 의 메모 칸(LittleFS)에서 /memo 의 .txt 를 USB 로 꺼낸다. 기기에는 쓰지 않는다.
필요한 블록만 읽는다(USB-Serial/JTAG 읽기가 느려 칸 전체 10MB 를 읽으면 오래 걸린다).
LittleFS 설정은 펌웨어(sdkconfig 의 CONFIG_LITTLEFS_*)와 같아야 한다.
"""
import argparse
import datetime as dt
import os
import struct
import sys
from pathlib import Path

PT_OFFSET, PT_SIZE = 0x8000, 0xC00   # ESP-IDF 칸 표 자리
BLOCK = 4096                         # 플래시 지우기 단위 = LittleFS 블록
LFS = dict(block_size=BLOCK, read_size=128, prog_size=128, cache_size=512,
           lookahead_size=128, name_max=64)  # 펌웨어 CONFIG_LITTLEFS_* 와 같게
MEMO_DIR = "/memo"
ESPRESSIF_VID, USB_JTAG_PID = 0x303A, 0x1001


def die(msg):
    sys.exit(f"pull_memos: {msg}")


def partitions(table):
    """ESP-IDF 칸 표를 읽는다: {이름: (종류, 하위, 자리, 크기)}."""
    out = {}
    for i in range(0, len(table) - 31, 32):
        e = table[i:i + 32]
        if e[:2] != b"\xaa\x50":
            continue
        typ, sub, off, size = e[2], e[3], *struct.unpack_from("<II", e, 4)
        name = e[12:28].split(b"\0")[0].decode("ascii", "replace")
        out[name] = (typ, sub, off, size)
    return out


def check_paperdeck(parts):
    """PAPERDECK 펌웨어의 칸 표인지 본다(다른 기기를 잘못 읽지 않게)."""
    st, bk = parts.get("storage"), parts.get("books")
    if not st or not bk or bk[1] != 0x40:
        die("this does not look like a PAPERDECK (no 'storage' and 'books' partitions).")
    return st[2], st[3]


class Device:
    """esptool 로 한 번 붙어 필요한 자리만 읽는다."""

    def __init__(self, port):
        try:
            from esptool.cmds import detect_chip
        except ImportError:
            die("esptool is missing. Run: pip install esptool littlefs-python")
        print(f"Connecting to {port} ...")
        self.esp = detect_chip(port=port)
        self.esp = self.esp.run_stub()
        self.read_count = 0

    def read(self, off, size):
        self.read_count += size
        return self.esp.read_flash(off, size)

    def close(self):
        try:
            from esptool.cmds import reset_chip  # esptool 5
            reset_chip(self.esp, "hard-reset")  # 기기가 다시 켜져 평소대로 돈다
        except ImportError:
            self.esp.hard_reset()  # esptool 4(ESP-IDF 5.5 에 딸린 것)
        self.esp._port.close()


class Image:
    """저장해 둔 덤프. 플래시 전체(칸 표 포함)나 메모 칸만."""

    def __init__(self, path):
        self.data = Path(path).read_bytes()
        self.read_count = 0

    def read(self, off, size):
        self.read_count += size
        return self.data[off:off + size]

    def close(self):
        pass


def lazy_context(src, base):
    from littlefs.context import UserContext

    class Lazy(UserContext):
        """읽을 때 그 블록만 가져와 기억한다. 쓰기는 거절한다."""

        def __init__(self):
            self.blocks = {}

        def read(self, cfg, block, off, size):
            if block not in self.blocks:
                self.blocks[block] = src.read(base + block * BLOCK, BLOCK)
            return bytearray(self.blocks[block][off:off + size])

        def prog(self, cfg, block, off, data):
            return -5  # LFS_ERR_IO: 기기에는 쓰지 않는다

        def erase(self, cfg, block):
            return -5

        def sync(self, cfg):
            return 0

    return Lazy()


def mtime_of(fs, path):
    """펌웨어가 붙인 시각 속성('t', 초). 없거나 시계를 맞추기 전이면 None."""
    try:
        raw = fs.getattr(path, "t")
    except Exception:
        return None
    if len(raw) not in (4, 8):
        return None
    t = int.from_bytes(raw, "little", signed=True)
    return t if t > 1_600_000_000 else None


def pull(src, base, size, out_dir):
    try:
        from littlefs import LittleFS
    except ImportError:
        die("littlefs-python is missing. Run: pip install esptool littlefs-python")
    fs = LittleFS(context=lazy_context(src, base), block_count=size // BLOCK, mount=True, **LFS)
    try:
        names = sorted(n for n in fs.listdir(MEMO_DIR) if n.endswith(".txt"))
    except Exception:
        die("no memo folder found on the device.")
    out_dir.mkdir(parents=True, exist_ok=True)
    for name in names:
        path = f"{MEMO_DIR}/{name}"
        with fs.open(path, "rb") as f:
            data = f.read()
        dest = out_dir / name
        dest.write_bytes(data)
        t = mtime_of(fs, path)
        if t:
            os.utime(dest, (t, t))
        print(f"  {name}  ({len(data):,} bytes)")
    return names


def find_port():
    try:
        from serial.tools import list_ports
    except ImportError:
        die("pyserial is missing. Run: pip install esptool littlefs-python")
    ports = [p.device for p in list_ports.comports()
             if p.vid == ESPRESSIF_VID and p.pid == USB_JTAG_PID]
    if not ports:
        die("no X4 found on USB. Wake it (power button) and use a data cable.")
    if len(ports) > 1:
        die(f"more than one Espressif device: {', '.join(ports)}. Choose one with -p.")
    return ports[0]


def main():
    ap = argparse.ArgumentParser(description="Copy memos off a PAPERDECK (Xteink X4) over USB.")
    ap.add_argument("-p", "--port", help="serial port of the X4 (found by itself if only one)")
    ap.add_argument("-o", "--out", help="folder to write the .txt files into")
    ap.add_argument("--image", help="read this flash dump instead of a device")
    a = ap.parse_args()
    out = Path(a.out) if a.out else Path(f"paperdeck-memos-{dt.datetime.now():%Y%m%d-%H%M}")

    src = Image(a.image) if a.image else Device(a.port or find_port())
    try:
        if a.image and len(src.data) < PT_OFFSET + PT_SIZE:
            base, size = 0, len(src.data)  # 메모 칸만 덤프한 것
        else:
            base, size = check_paperdeck(partitions(src.read(PT_OFFSET, PT_SIZE)))
        print(f"Reading memos into {out}/")
        names = pull(src, base, size, out)
    finally:
        src.close()
    print(f"Done: {len(names)} memo(s), read {src.read_count / 1024:.0f} KB from the device.")


if __name__ == "__main__":
    main()
