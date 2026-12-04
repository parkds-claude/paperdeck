# Third-party notices

PAPERDECK's own code is under the MIT License (see LICENSE). It builds on the work below.

## SUMI (MIT)

The X4 panel command sequence, the fast and grey waveform voltages, the button ADC thresholds,
the battery curve and the deep-sleep pin handling in `firmware/main` (`epd`, `wave`, `board`, `ladder`,
`screen`, `reader`) follow SUMI, a firmware for the Xteink X4. https://github.com/psychoplath9450/SUMI

SUMI itself builds on CrossPoint Reader and Papyrix (both MIT).

```
MIT License

Copyright (c) 2025 Dave Allie (CrossPoint Reader / Papyrix)
Copyright (c) 2025-2026 SUMI Contributors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## Fonts (SIL Open Font License 1.1)

1. **Noto Sans CJK KR** (Google, Adobe). The screen fonts `firmware/main/font/hmf26.bin` and `hmf19.bin`
   are bitmaps rendered from Noto Sans CJK KR Medium by `hangul-memo/tools/make_font.py`.
2. **Pretendard** (Kil Hyung-jin) and **JetBrains Mono** (JetBrains). The sleep-screen picture
   `firmware/main/art/off.bin` is rendered with these by `firmware/tools/make_off_screen.py`.

The font files themselves are not included. The OFL text: https://openfontlicense.org

## Fetched at build time (not included in this repository)

1. **ESP-IDF** and its **NimBLE** Bluetooth host, Apache License 2.0, Espressif Systems and the Apache Software Foundation.
2. **esp_littlefs** (joltwallet/littlefs, MIT, Brian Pugh) with **littlefs** (BSD-3-Clause, the littlefs authors and Arm Limited).
3. Python tools use **esptool** (GPL-2.0-or-later, Espressif) and **littlefs-python** (BSD-3-Clause) as separate programs.
