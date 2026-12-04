# PAPERDECK

**Think. Write. Nothing else.**

PAPERDECK turns an Xteink X4 e-paper reader and any Bluetooth LE keyboard into a small, quiet writing machine.
No apps, no feeds, no notifications: a page, a cursor and your words.

It types Korean (Dubeolsik) and English. Hangul is composed on the device itself.

![PAPERDECK sleep screen](docs/images/sleep-screen.png)

[한국어 설명: README.ko.md](README.ko.md)

## The device

![PAPERDECK device: top, front and right views](docs/images/device.png)

The X4 is a small e-paper reader, about 114 × 69 × 5.9 mm.
PAPERDECK uses it in landscape, with the button edge on the right. (Labels in the picture are in Korean.)

1. **Screen**: 4.3-inch e-paper, 800 × 480.
2. **Four buttons**: two long bars on the right edge, two buttons per bar.
   From the top: next memo, previous memo, Confirm, Back.
3. **Power**: top edge, left. Puts the device to sleep and wakes it.
4. **Page bar**: top edge, near the middle. Turns pages while you read a book.

Inside: ESP32-C3 (Wi-Fi and BLE), 650 mAh battery, USB-C. Sizes are approximate, from published reviews.

## What you need

1. An **Xteink X4** (ESP32-C3, 800 × 480 e-paper).
2. A **Bluetooth LE keyboard**. Tested with a Logitech Craft.
   Keyboards that only speak Classic Bluetooth will not pair: the X4's chip has BLE only.
3. A computer with **ESP-IDF 5.5** and a USB-C data cable.

## What it does

1. **Write.** Memos are saved as plain UTF-8 text on the X4's flash (about 9.9 MB, up to 6,000 characters per memo).
2. **Korean and English.** Switch with the 한/영 key (LANG1) or Right Alt. Caps Lock works in English mode.
3. **Fast e-paper.** A custom fast waveform keeps typing responsive. The screen is fully redrawn only when you ask
   (Ctrl+R or Confirm) or after a minute of rest.
4. **Read.** Load a few EPUB books and read them between writing sessions.
5. **Take your words with you.** Copy every memo to your computer over USB (`pull_memos.py`).
6. **Optional:** send memos to Apple Notes over Wi-Fi through your own `notes-bridge` (Mac only, advanced).

## Buttons

The four front buttons sit at the right edge of the sleep screen. From the top:

1. **Right**: next memo.
2. **Left**: previous memo.
3. **Confirm**: save and redraw the screen. **Hold for 2 seconds to pair a keyboard.**
4. **Back**: read books. Back again returns to your memo.

The power button puts the X4 to sleep and wakes it. The X4 also sleeps after 5 minutes without input.
Your memo is saved first.

In the reader, the two buttons beside the power button turn pages, Left and Right change books,
and Confirm redraws the page. Typing on the keyboard takes you back to your memo.

## Keyboard shortcuts

1. **Ctrl+S**: save.
2. **Ctrl+N**: new memo.
3. **Ctrl+R**: redraw the screen (clears e-paper ghosting).
4. **Ctrl+W**: Wi-Fi menu, to send memos to Notes (needs notes-bridge).
5. **Ctrl+A**: select all. Backspace then clears it.

## Install

**Back up first.** Flashing PAPERDECK replaces the X4's stock firmware and partition table.
`tools/backup.sh` saves the whole 16 MB flash and `tools/restore.sh` puts it back.
Reading 16 MB over the X4's USB port is slow and can take tens of minutes. Do it once and keep the file.

```sh
git clone <this repository> paperdeck
cd paperdeck/firmware
. $HOME/esp/esp-idf/export.sh          # your ESP-IDF 5.5
tools/backup.sh /dev/cu.usbmodemXXXX   # once. Wake the X4 first (power button)
tools/flash.sh  /dev/cu.usbmodemXXXX   # builds and flashes. Refuses without a backup
```

On Linux the port looks like `/dev/ttyACM0`, on Windows like `COM5`.
A sleeping X4 is not on USB, so press power to wake it before any command.

## Pair a keyboard

1. Hold **Confirm** for 2 seconds. The X4 starts looking for keyboards.
2. Put the keyboard in pairing mode (on a Logitech Craft, hold an Easy-Switch key).
3. Type the six digits shown on the X4, then press Enter.

After that the keyboard reconnects by itself whenever it wakes up. Back cancels pairing.

## Copy your memos out

```sh
pip install esptool littlefs-python
python3 tools/pull_memos.py            # writes ./paperdeck-memos-YYYYMMDD-HHMM/*.txt
```

It only reads, and the X4 restarts when it is done.
Each file keeps the time the memo was saved, once the X4's clock has been set.

## Books

```sh
tools/books.sh /dev/cu.usbmodemXXXX book1.epub book2.epub
```

Books live in their own 1 MB area. Loading replaces all books and does not touch your memos.
Only load books you have the right to copy.

## Sending to Apple Notes (optional, advanced)

`notes-bridge/` is a small Python server for a Mac. The X4 sends changed memos to it over HTTPS,
and it files them into a "PaperDeck" folder in Notes. The X4's clock is set from the same server.
You need a URL the X4 can reach (for example through a tunnel) and a shared key.
See [notes-bridge/README.md](notes-bridge/README.md).

## Layout

```
firmware/      ESP-IDF project for the X4 (main/, test/, tools/)
hangul-memo/   Hangul composition, key decoding and the text editor (plain C++, tested on a computer)
shared/        Storage, Wi-Fi sync, status text, BLE report parsing
notes-bridge/  Optional Mac server for Apple Notes
```

Tests that run on a computer: `firmware/test/run_tests.sh`, `hangul-memo/test/run_tests.sh`
and `python3 firmware/test/pull_memos_test.py`.

Most code comments are in Korean.

## Status

A personal project, shared as is. It is used daily on one X4 with a Logitech Craft.
Other BLE keyboards that send the standard HID keyboard report should work, but not every model has been tried.

## License

MIT, see [LICENSE](LICENSE). Third-party notices (SUMI, fonts, ESP-IDF and its components) are in [NOTICE.md](NOTICE.md).
The X4 display, button and battery handling follow [SUMI](https://github.com/psychoplath9450/SUMI) (MIT).

PAPERDECK is not affiliated with Xteink or Logitech.
