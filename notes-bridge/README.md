# notes-bridge (optional, Mac only)

A small server that takes memos from PAPERDECK over Wi-Fi and files them into Apple Notes,
in a folder called **PaperDeck**. Notes then syncs them to your other Apple devices through iCloud.
It also tells the X4 the time, so saved memos carry real dates.

You do not need it to use PAPERDECK. Without it, copy your memos out over USB (`firmware/tools/pull_memos.py`).

맥 메모 앱으로 메모를 보내는 작은 서버입니다(선택). 없어도 종이덱은 돌고, 메모는 USB 로 꺼냅니다.

## How it works

```
X4 --Wi-Fi, HTTPS--> your public URL --(tunnel)--> this Mac 127.0.0.1:5107 --osascript--> Notes
```

1. Every request is signed (HMAC-SHA256) with a key shared by the Mac and the X4, and uses a one-time nonce.
2. Memo text is not written to files or logs. `state/notes.json` keeps only memo number to note id.
3. It never deletes notes.
4. Only the Python standard library is used. The Mac's own `/usr/bin/python3` is enough.

## Set up

1. **Make the key.** `tools/make_key.sh` puts a random key in your login keychain
   (service `paperdeck.notes-bridge`, account `paperdiy`) and writes the same key to `shared/NotesSecret.h`
   for the firmware. Never commit that file.
2. **Allow Notes once.** Run `./run.sh` in one terminal and `python3 tools/send_test.py` in another.
   macOS asks whether the terminal may control Notes; allow it. A test note appears in the PaperDeck folder.
3. **Start at login.**
   ```sh
   mkdir -p state && chmod 700 state
   sed "s#__BRIDGE_DIR__#$PWD#g" launchd/io.paperdeck.notes-bridge.plist.template \
     > ~/Library/LaunchAgents/io.paperdeck.notes-bridge.plist
   launchctl bootstrap gui/$(id -u) ~/Library/LaunchAgents/io.paperdeck.notes-bridge.plist
   ```
4. **Give it a public HTTPS URL.** The X4 connects to the internet through your Wi-Fi and needs a URL it can reach,
   for example a Cloudflare Tunnel route from `https://your.domain/papermemo/` to `http://127.0.0.1:5107`.
   Check it: `curl -s https://your.domain/papermemo/v1/health`.
   Some tunnels block Python's default User-Agent; the X4 and `send_test.py` send `PaperDeck-Memo/1`.
5. **Tell the firmware.** In `firmware/`, run `idf.py menuconfig`, open "PaperDeck X4 memo" and set
   "notes-bridge base URL" to `https://your.domain/papermemo/v1/`. Build and flash again.
6. **On the X4:** press Ctrl+W, pick your Wi-Fi, type its password, and send.
   After that the X4 also sends by itself after a minute of rest when it knows a Wi-Fi network.

Settings: `NOTES_BRIDGE_PORT` (default 5107) and `NOTES_BRIDGE_FOLDER` (default PaperDeck).

## Test

```sh
python3 -m unittest discover -s tests -t .
```
