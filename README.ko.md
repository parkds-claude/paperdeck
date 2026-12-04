# 종이덱 PAPERDECK

**Think. Write. Nothing else.**

종이덱은 전자종이 리더 Xteink X4 와 블루투스 LE 키보드로 만드는 작은 글쓰기 기계입니다.
앱도, 알림도, 피드도 없습니다. 종이 한 장과 커서, 그리고 내 글만 있습니다.

한글(두벌식)과 영어를 씁니다. 한글 조합은 기기 안에서 합니다.

![종이덱 잠 화면](docs/images/sleep-screen.png)

[English: README.md](README.md)

## 기기

![종이덱 기기: 윗면 · 앞면 · 오른쪽 옆면](docs/images/device.png)

X4 는 약 114 × 69 × 5.9 mm 인 작은 전자종이 리더입니다.
종이덱은 X4 를 가로로 눕히고, 단추가 있는 쪽을 오른쪽에 두고 씁니다.

1. **화면**: 4.3인치 전자종이, 800 × 480.
2. **단추 넷**: 오른쪽 가장자리의 긴 막대 둘입니다. 막대마다 단추가 둘입니다.
   위에서부터 다음 메모, 앞 메모, Confirm, Back.
3. **전원 단추**: 윗변 왼쪽. 재우고 깨웁니다.
4. **쪽 넘김 막대**: 윗변 가운데쯤. 책을 읽을 때 쪽을 넘깁니다.

칩은 ESP32-C3(Wi-Fi · BLE), 전지는 650 mAh, 단자는 USB-C 입니다. 치수는 리뷰 기사의 대략값입니다.

## 준비물

1. **Xteink X4**(ESP32-C3, 800 × 480 전자종이).
2. **블루투스 LE 키보드**. 로지텍 Craft 로 시험했습니다.
   일반(Classic) 블루투스만 되는 키보드는 붙지 않습니다. X4 의 칩은 BLE 만 됩니다.
3. **ESP-IDF 5.5** 가 깔린 컴퓨터와 데이터용 USB-C 선.

## 하는 일

1. **쓰기.** 메모는 X4 플래시에 UTF-8 글 파일로 저장됩니다(약 9.9MB, 메모 한 편 6천 자까지).
2. **한글과 영어.** 한/영 키(LANG1)나 오른쪽 Alt 로 바꿉니다. Caps Lock 은 영문 모드에서 됩니다.
3. **빠른 전자종이.** 맞춤 빠른 파형으로 타이핑이 밀리지 않습니다.
   화면 전체 새로 그리기는 사용자가 청할 때(Ctrl+R, Confirm)나 1분 쉰 뒤에만 합니다.
4. **읽기.** EPUB 책 몇 권을 넣어 글쓰기 사이에 읽습니다.
5. **글 꺼내기.** USB 로 모든 메모를 컴퓨터에 복사합니다(`pull_memos.py`).
6. **선택:** 직접 띄운 `notes-bridge` 로 Wi-Fi 를 거쳐 맥 메모 앱에 보냅니다(맥 전용, 고급).

## 단추

앞 단추 넷은 잠 화면의 오른쪽 끝에 있습니다. 위에서부터:

1. **오른쪽**: 다음 메모.
2. **왼쪽**: 앞 메모.
3. **Confirm**: 저장하고 화면을 새로 그립니다. **2초 누르면 키보드 짝짓기.**
4. **Back**: 책 읽기. 다시 누르면 메모로 돌아옵니다.

전원 단추는 재우고 깨웁니다. 5분 동안 키 · 단추가 없어도 잡니다. 잠들기 전에 메모를 저장합니다.

책 읽기에서는 전원 단추 옆 두 단추로 쪽을 넘기고, 왼쪽 · 오른쪽으로 책을 바꾸고,
Confirm 으로 새로 그립니다. 키보드로 글을 치면 메모로 돌아갑니다.

## 키보드 단축키

1. **Ctrl+S**: 저장.
2. **Ctrl+N**: 새 메모.
3. **Ctrl+R**: 화면 새로 그리기(전자종이 잔상 지우기).
4. **Ctrl+W**: Wi-Fi 메뉴. 메모 앱에 보냅니다(notes-bridge 가 있어야 함).
5. **Ctrl+A**: 전체 고르기. 이어서 Backspace 면 모두 지웁니다.

## 설치

**먼저 백업하십시오.** 종이덱을 구우면 X4 의 원래 펌웨어와 칸 표가 바뀝니다.
`tools/backup.sh` 가 16MB 전체를 저장하고, `tools/restore.sh` 가 되돌립니다.
X4 의 USB 로 16MB 를 읽는 데는 수십 분이 걸릴 수 있습니다. 한 번 해 두고 파일을 잘 보관하십시오.

```sh
git clone <이 저장소> paperdeck
cd paperdeck/firmware
. $HOME/esp/esp-idf/export.sh          # 깔아 둔 ESP-IDF 5.5
tools/backup.sh /dev/cu.usbmodemXXXX   # 한 번만. 먼저 전원 단추로 X4 를 깨웁니다
tools/flash.sh  /dev/cu.usbmodemXXXX   # 빌드하고 굽습니다. 백업이 없으면 굽지 않습니다
```

리눅스에서는 포트가 `/dev/ttyACM0`, 윈도에서는 `COM5` 같은 꼴입니다.
잠든 X4 는 USB 에 보이지 않습니다. 명령 전에 전원 단추로 깨우십시오.

## 키보드 짝짓기

1. **Confirm** 을 2초 누릅니다. X4 가 키보드를 찾기 시작합니다.
2. 키보드를 짝짓기 상태로 둡니다(로지텍 Craft 는 Easy-Switch 키를 길게).
3. X4 에 나온 숫자 6자리를 키보드로 치고 Enter 를 누릅니다.

그 뒤로는 키보드를 깨우면 저절로 다시 붙습니다. 찾는 중에 Back 을 누르면 그만둡니다.

## 메모 꺼내기

```sh
pip install esptool littlefs-python
python3 tools/pull_memos.py            # ./paperdeck-memos-날짜-시각/ 에 .txt 로 씁니다
```

읽기만 하고, 끝나면 X4 가 다시 켜집니다.
X4 의 시계가 맞춰진 뒤에 저장한 메모는 그 저장 시각이 파일에 남습니다.

## 책 넣기

```sh
tools/books.sh /dev/cu.usbmodemXXXX 책1.epub 책2.epub
```

책은 메모와 따로 1MB 칸에 들어갑니다. 넣을 때마다 앞의 책은 모두 바뀌고, 메모는 그대로입니다.
복사할 권리가 있는 책만 넣으십시오.

## 맥 메모 앱으로 보내기(선택, 고급)

`notes-bridge/` 는 맥에서 도는 작은 Python 서버입니다. X4 가 바뀐 메모를 HTTPS 로 보내면
메모 앱의 PaperDeck 폴더에 넣습니다. X4 의 시계도 이 서버로 맞춥니다.
X4 가 닿을 수 있는 주소(터널 등)와 함께 쓰는 열쇠가 있어야 합니다. [notes-bridge/README.md](notes-bridge/README.md) 를 보십시오.

## 폴더

```
firmware/      X4 용 ESP-IDF 프로젝트(main/, test/, tools/)
hangul-memo/   한글 조합 · 키 풀기 · 글 편집기(순수 C++, 컴퓨터에서 시험)
shared/        저장 · Wi-Fi 보내기 · 상태 글 · BLE 보고서 풀기
notes-bridge/  맥 메모 앱 서버(선택)
```

컴퓨터에서 도는 시험: `firmware/test/run_tests.sh`, `hangul-memo/test/run_tests.sh`,
`python3 firmware/test/pull_memos_test.py`.

## 지금 상태

개인 작업을 그대로 나눕니다. X4 한 대와 로지텍 Craft 로 날마다 씁니다.
표준 HID 키보드 보고서를 보내는 다른 BLE 키보드도 될 것으로 보지만, 모든 모델을 시험하지는 못했습니다.

## 라이선스

MIT 입니다([LICENSE](LICENSE)). 남의 것(SUMI, 글꼴, ESP-IDF 와 그 부품)의 고지는 [NOTICE.md](NOTICE.md) 에 있습니다.
X4 의 화면 · 단추 · 전지 다루기는 [SUMI](https://github.com/psychoplath9450/SUMI)(MIT)를 따랐습니다.

종이덱은 Xteink, 로지텍과 관계가 없습니다.
