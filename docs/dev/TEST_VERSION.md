# Test version

`python3 build.py test` makes a second game, **Fura3DXPlus Test**, that plays its tests by itself. You watch each one and say whether it was right. It is installed beside the usual game, with its own save, so it cannot overwrite either.

The test version is the Full edition. The code is the same as in the usual build; the tests only show when they are turned on (§3).

## 1. Building and installing it

`python3 build.py test` builds for all four platforms into `output/test/`. For some of them: `python3 build.py test --platforms linux,switch`.

| Platform | What is in `output/test/` | Its own | Game data |
|---|---|---|---|
| Linux | `linux/play.sh` | Save: `linux/save` | `output/data`, shared |
| Windows | `windows/play.bat` | Save: `windows/save` | `output/data`, shared |
| Switch | The folder `switch/Fura3DXPlus-Test`, for `sdmc:/switch/` | Title ID `0100F4A03D00DE00`, a `TEST` ribbon on the icon, save in its folder | The installed Fura3DXPlus's |
| Android | `android/Fura3DXPlus-Test.apk` and `Fura3DXPlus-data.zip` | App `com.furahan.fura3dxplus.test`, a `TEST` ribbon | The zip, chosen once at the first start |

`output/` is not in git. The packages and the zip hold data of the arcade game: never share them.

## 2. Running the tests

1. Start it. The list of tests opens after the logos.
2. Choose a test. A card says what to look for. `START`.
3. The test drives by itself. The line at the bottom shows the FPS. `PAUSE`, `BACK` or a tap ends it early.
4. Answer `PASS`, `FAIL`, `AGAIN` or `SKIP`. The next open test comes up.
5. `SEND THE RESULTS` at the bottom of the list writes them to `exports` in the save folder. A phone also opens its share sheet.

Each answer is saved at once, so you can stop and go on another day. If the game crashed during a test, that test says `CRASHED` at the next start.

A result has the average FPS and the longest frame of the race, and the same for the cars coming in where a test shows that scene:

```
TB8 PASS 2026-12-30 21:04, 58.9 FPS on average, longest frame 24 ms; cars coming in: 143.8 FPS, longest frame 9 ms
```

The tests use a stock car and their own settings. Tests that need hands stay on the list of manual tests: how driving feels, the sound by ear, two machines, imports.

## 3. For developers

- **The tests** are one table in `src/testrun.h`: ID, title, what to look for, and the race. The race is written with the hooks of [`TESTING.md`](../TESTING.md) without `MT3DX_`; the other words (`SECS`, `FINISH`, `NEXTCAR` and so on) are explained at the top of that file. To add a test, add a line.
- **The flow** is in `src/app.c` (`tr_*`), beside the benchmark's. Lite has none of it.
- **What turns it on:** `MT3DX_TESTS=1`. `play.sh` and `play.bat` set it, on the Switch `build.py` sets a mark inside the program (`test_mark` in `main_switch.c`), Android by the app's name (`main_android.c`).
- **`MT3DX_TESTS=auto`** runs every open test once with nobody there, leaves it as `SKIP`, sends the results and logs `test: all done`. It finds crashes, not wrong pictures.
- **The results file** is `tests.txt` in the save folder. Delete it to begin again.
- **Test:** `test/testrun_test.c` (the table, the results file, the mark after a crash).

A story race with its movie cannot be a test yet: the scenes are local races and the benchmark only.
