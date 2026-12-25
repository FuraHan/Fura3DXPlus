# Fura3DXPlus Web

The Full edition in a browser: WebAssembly, WebGL 2, the game data kept on the player's own device. State on 2026-12-24: **every offline mode plays, 60 fps at 1080p on an integrated Intel GPU; versus for 2 to 4 players of the same web host**, tried by the user over LAN (2026-12-25). Done for now; what could come later is at the end. Game code of `v1.4.2`. Only the sources are in git: `build/` holds the game data, the program and a private key, never share it.

## Play it
```bash
python3 serve.py            # http://localhost:23872/ (this computer only)
```
Needs `pip install websockets` (Arch: `python-websockets`). Port 23872: 3872 is FURA on a phone's keys, 23872 is registered to nobody; `--port N` takes another.
Open it in a Chromium browser, pick the data once (`build/packed.zip`, or the `output/data` folder), press Play. The browser keeps data and save for each address and port apart: another port or `https://...` starts empty (carry the save over with SAVE DATA). The data stays in the browser's private storage; later visits start in 2 to 3 s and need no data.

## From a phone, or another computer
Browsers give a page threads and private storage only on `localhost` or over https, so the other devices get https, with a certificate made here (`build/cert/`).
```bash
sudo ufw allow from 192.168.1.0/24 to any port 23872 proto tcp comment 'Fura3DXPlus Web'   # once; your own network's numbers
python3 serve.py --lan --data build/packed.zip
```
It prints the address and a QR code. The browser warns once, because the certificate is our own: Advanced, Proceed. Close the firewall again: `sudo ufw delete allow from 192.168.1.0/24 to any port 23872 proto tcp`.

`--data ZIP` hands the game data out: the page then offers **Download the game data**, once, resumable. **It is the arcade game's data: only for your own devices, never on a public host.** While it runs with `--lan`, anyone on the network can take it. Without `--data` the host refuses it and the player brings their own.

Without a warning or a firewall change:
- **USB cable:** `adb reverse tcp:23872 tcp:23872`, then `http://localhost:23872` on the phone.
- **Tailscale:** `sudo tailscale serve --bg 23872` (switch HTTPS certificates on in its admin page first; this computer's Tailscale name then stands in a public list). Works away from home. `sudo tailscale serve reset` ends it.

## Versus
Each web host is a LAN of its own: LAN, HOST A GAME; the others see it under GAMES NEARBY. Only players of the same `serve.py` see each other, whatever address they came by. 2 to 4 cars.
- `serve.py` gives each page an address (10.73.x.y) and passes packets on: to one player, or the search to all. It stamps the sender itself, takes only pages of its own host, and limits size, rate and players (64). It knows nothing about the game.
- In the game: `common/loopsock.c` with `-DLOOP_FAR`, and `roomsock.c`. `src/` is unchanged. The address comes from the page's own secret, so a player whose connection dropped comes back as the same player.
- **The hosting player must keep the page in front:** a browser stops a hidden tab, and the others lose the game after 5 s. Packets between two joined players pass through the hosting player's page: twice the delay over the internet, nothing on Wi-Fi.
- ONLINE VERSUS and the online services are off (`MT3DX_NO_NET`).

## Build it
Needs Emscripten in `~/emsdk` (made with 7.0.5) and the generated `src/phys/phys_rc.c`.
```bash
. ~/emsdk/emsdk_env.sh
../common/sync.sh web && make -j12        # about 25 s cold; the site ends in build/site/
```
- `sync.sh` copies `src/` to `build/src` and applies `patches/port.patch` (none needed so far). After an edit in `build/src`: `../common/mkpatch.sh web`, or the next sync loses it.
- The program and `phys.img` must be of one conversion. The build writes the hash into `build.json`; the import refuses other data.
- The packed data (933 MB, lossless, from 3.2 GB): `tools/mini.py --scenery full --roads full --cars full --night --ghosts 0 --bgm-kbps 0`, then zip the folder. **It is the arcade game's data: never share or host it.**

| File | What |
|---|---|
| `main_web.c` | the frontend: frame, keys, mouse, touch, pads, sound mixing, test hooks |
| `page.js`, `index.html` | the page: import, start, input events, fullscreen, save files in and out |
| `import.js` | worker: unpacks the zip or copies the folder into OPFS, checks CRC and `phys.img`, resumes |
| `audio.js` | AudioWorklet: plays the ring `main_web.c` fills |
| `vao.js` | a fix for Emscripten's `FULL_ES2` (below) |
| `serve.py`, `test_serve.py` | the host: page, https, game data (`--data`), the players' network; its test |
| `roomsock.c` | the game's end of that network |
| `filecache.c` | the game data read in blocks: a read is a trip to the storage's thread, and the C library's are 1 KB; its self-check is at its end |
| `test.mjs`, `modes.sh`, `versus.sh`, `sheet.py` | headless browser runs, every mode by script, races between browsers, pictures side by side |

## Measured (Brave 159.1 headless, Intel UHD of an 11th gen laptop, 2026-12-24)
| | |
|---|---|
| Physics against Linux | 52 cars on 3 courses: 156 of 156 result lines identical |
| Time Attack (0.9 km, autopilot) | 0'24"184 and all four section times, same as Linux |
| Race, flat out, 1280x720 and 1920x1080 | 16.67 ms steady (a screenshot by `test.mjs` costs one frame of up to 160 ms); the game's own part 3 to 8 ms |
| Local Multi 4 at 1920x1080 | 16.67 ms steady |
| Play pressed to the game running | 0.85 s (1.8 s before the page prepared the program and the screen's rate ahead, and before `filecache.c`); held to one CPU thread 1.3 s (2.35 s) |
| Play pressed to the title | about 1.5 s (15 s before: the maker logos and the notice are skipped now, `main_web.c`) |
| Hitch while a race loads | 0.1 to 0.35 s; Local Multi and NPC Versus 1 to 2 s |
| Import: zip 933 MB / folder 933 MB / 3 GB zip | 4.5 to 9 s / 5 s / 17 s (slower on a busy disk) |
| Page to title | 1.5 to 3 s |
| Memory | 512 MB, never grew |
| Sound | 46 ms ahead (35 ms at worst), no gap in 10 s of a race, also with Local Multi 4 |
| Program download | 2.3 MB, once (8.6 MB unpacked) |
| Data from the host: `localhost` / https | 5 s / 5 s; all 1862 files as the source; goes on after the host was stopped halfway |
| Versus, `localhost` against https, 1 km | 60.31 s and 60.33 s, the same places on both; no packet lost, 16.67 ms |
| Versus with 4 players, one leaving; 60 ms, 20 ms jitter and 3% loss faked | 16.67 ms on all; the race goes on |
| Host stopped for 2 s in a race | both back with their addresses in 3 s, the race goes on |

Modes run by script: Time Attack (to the results), Story, Ghost Battle, 10 outrun, Free Drive, Open Roam, NPC Versus, Local Multi 4, Replay, Free Cam. No `rc:` or WebGL errors.

**On a real phone:** the owner opened and played it (2026-12-24); fps, heat and long races not measured. **Not tested:** Firefox / Zen, Safari, a real pad, sound by ear, the browser's own folder picker (its files were handed over by script), fullscreen (headless refuses it), a long session.
**Not there:** attract and story videos (skipped), video recording, play over the internet, `BLACK LEVEL` and the 4:3 frame options. After an export the game says `DOWNLOADS/SUPER3DX`; the file is in the browser's download folder.

## What went wrong, and why
- **HUD drawn, road and cars missing:** `-sFULL_ES2` keeps the list of vertex arrays read from plain memory once for the whole context, not for each vertex array object. The HUD's pointers replaced the models'. `vao.js` swaps the list with the object. It overrides the `emscripten_gl...` names: the engine looks the calls up by name, and those end there.
- **Imports that stood still:** a forced disk write for each of 1862 small files (and one for the log) made the disk stop for up to a minute. Only files over 1 MB are forced now, and a resume compares sizes. Before: 22 of 36 runs over 12 s; after: 15 of 15 in 2.5 to 4 s.
- **Free space:** Brave's `storage.estimate()` always says 2 GB and lets more be written, so nothing is refused beforehand.
- **Test runs:** storage belongs to host and port (`PROFILE/port`). With `MT3DX_SCRIPT` the logos play and its first key skips them; without it the first key is START, whatever it is. Scripted runs are silent without `MT3DX_AUDIO=1`.

## Test it
```bash
node test.mjs --profile=build/profile --import=build/packed.zip       # once: a profile with the data
./modes.sh build/profile build/t/x ta story npc                       # three at once; JOBS=1 for speeds
python3 test_serve.py
node test.mjs --profile=build/p --url=http://localhost:23872/ --import=host   # with serve.py --data running; then:
./versus.sh build/p http://localhost:23872/ build/t/v 2
../../.super3dx/venv/bin/python sheet.py build/t/x.png build/t/x/*/030.png
```
`BROWSER=` picks another Chromium. Any `MT3DX_*` hook of `docs/TESTING.md` works in the address: `http://localhost:23872/?play&MT3DX_GOTO=10`.

## Where the data comes from
1. **The player brings it.** The site holds only the program. Same data as the PC version. The way for any host other people reach.
2. **The host supplies it (`--data`, for tests on your own devices).** 0.93 GB a player, once. In public it means handing out Bandai Namco's files, against this repository's rules.

`game.wasm` holds the recompiled arcade code, as every other build does. Putting the site online publishes that too: a decision for the owner, not a default.

Storage limits: Chrome 60% of the disk; Firefox 10% of the disk, at most 10 GB; Safari deletes a site's data after 7 days of use without a visit. So: export the save (OPTIONS, GAMEPLAY, SAVE DATA).

## Online: what comes next
Browsers cannot open UDP sockets, which the PC's netcode uses; they have WebSocket (built above: always works, stalls when a packet is lost) and WebRTC / WebTransport (closer to UDP, more work). The arcade's versus is a link of four cabinets: four cars, for good. A shared city needs its own network layer beside it. Each a job of its own:
1. **Shared city, first version.** Open Roam and a new `roam_net.c` over the same relay: place, speed and look of each car about 15 times a second, the nearest 12 or so sent back, smoothed and drawn like rivals. Cars pass through each other. One room a city, with a limit.
2. **City extras.** Names, chat, crews, challenging someone nearby to a versus race.
3. **The versus host inside `serve.py`:** half the delay, and a hidden tab hurts nobody. WebRTC if WebSocket stutters on real connections.

Web players meet web players only, for now.
