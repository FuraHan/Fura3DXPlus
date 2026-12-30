# Benchmark

`EXTRAS > BENCHMARK` measures how fast the game runs on a device: the same three races every time, driven by CPU drivers, with a report at the end. Full edition only (`#ifndef FURA_LITE`).

## 1. For the player

1. Close other apps. A phone should be cool and charged.
2. `RUN THE BENCHMARK`. It takes 3 to 4 minutes with the loading. Nobody drives.
3. The numbers are on the page afterwards, and in a text file.

`PAUSE` or `BACK` stops it, so does a tap in the second and third race, or leaving the app. A stopped run has no result.

| Race | What it is | What it is hard on |
|---|---|---|
| `STORY 111` | Episode 111, the Namco one, on C1 at night | A normal race: neon, lights, reflections |
| `12 CARS` | A team battle on C1 by day: 12 cars, 2 teams, random parts (the same ones each time), one view | The physics, and many dressed cars |
| `4 VIEWS` | 4 cars on the Wangan by day, 4 split views | Drawing everything four times |

**Your graphics settings are used as they are.** To compare two settings, run it once with each. Your save, your car and your other settings are not used and not changed.

### The numbers

| Row | Meaning |
|---|---|
| `AVERAGE FPS` | Pictures a second over the whole race |
| `1% LOW` | The rate of the slowest picture in a hundred. Far under the average: it stutters |
| `CPU` | The processor's work for a picture: physics and drawing |
| `WAIT FOR GPU` | How long the graphics chip still needs when the processor is done. Many PC and Switch chips start before that, so a small number does not say that the chip is fast |
| `GAME SPEED` | 100% as it should be. Less: the device is too slow and the game runs in slow motion |
| `HELD BACK BY` | `CPU`, `GPU`, or `SCREEN`: the device is fast enough and waits for its screen |

A PC runs the races with no vsync and no FPS limit. Phones and the Switch cannot go past their screen's rate, so at a steady 60 look at `CPU` and `WAIT FOR GPU`: 16.7 ms is the whole time a picture has.

### Sending the result

| Device | How |
|---|---|
| Android | `SEND THE RESULT` opens the share sheet with the text. A copy of the file is in `Downloads/Fura3DXPlus` (Android 10 and up) |
| PC | `COPY THE RESULT` puts the text on the clipboard. The file is in `exports` in the save folder; Windows has `OPEN EXPORTS FOLDER` |
| Switch | The file is in `exports` in the save folder on the SD card |

The report has the benchmark's version, the game's version, the date, the device's model, its system, chip, GPU and driver, the picture's sizes, the results, and every row of the `DISPLAY` and `GRAPHICS` pages. It has no name, address, serial number or path.

Compare only reports with the same `FURA3DXPLUS BENCHMARK` number: another number means other races. A line `THE RACE ENDED EARLY` or `A TEST'S SHORT RUN` means that race cannot be compared.

## 2. Why the races are the same each time

- **Length:** a race counts from GO, then 120 steps (2 s) to settle, then 2700 game steps (45 s at full speed). Steps, not seconds: a slow device drives the same stretch of road as a fast one.
- **Chance:** one constant seed (`BENCH_SEED`) for the drivers, the cars, their parts and the traffic.
- **Fixed for the run** (`menu_bench_rules()`): the car, its tune (17 + 17), camera and its field of view, camera shake, song, no time limit, story lines on, no replay recording.
- **The quality steps** that lower the picture when a race is slow (`DYNAMIC RESOLUTION`) stand still at the top one, or every device would measure another picture. So `DYNAMIC RESOLUTION` `ON` and `OFF` give the same numbers here. A step fixed after a lost GPU stays, and the report says so.

`log.txt` has a line `bench: <race>, step 2820:` with the place of every car. It must be the same in each run on a device.

## 3. How it works

| File | Part |
|---|---|
| `src/bench.h` | What is kept of a frame, `bench_stats()`, the names and lengths. No GL: `test/bench_test.c` |
| `src/app.c` `bench_record()`, `bench_step()`, `bench_look()` | A frame's times in memory, the steps from GO, the look at the GPU. Nothing is written while a race runs |
| `src/app.c` `bench_tick()`, `bench_scene()`, `bench_end()` | Before each frame: starting a race, going on to the next, stopping |
| `src/app.c` `bench_report()`, `bench_device()` | The text and the page's table |
| `src/menu.c` `bench_rows()`, `draw_bench()`, `menu_settings_text()` | The page; the options as text, read from `page_rows()`, so a new option is in the report by itself |
| `MainActivity.shareText()`, `app_share_hook()` | Android's share sheet |

- **The player's menus** (`G.menu`) are copied before the run and put back after it. While it runs `options_save()` and `garage_save()` do nothing.
- **The story race** is the episode's second one, started without the first one's carry-over (`car_story_end(1)`). Its opening movie is closed at once.
- **The GPU:** every 120 steps one frame starts with an idle GPU (`glFinish()`) and is waited for at its end. That frame and the next three do not count, because the wait makes them late. The CPU's work in these frames decides `HELD BACK BY`: in all others the drawing can hold a wait for a GPU that is behind.
- **Another race, car or length:** raise `BENCH_VERSION`.

## 4. For developers

- `MT3DX_BENCH_AUTO=<seconds>` runs it at the start and then quits. 0 is the whole length. `MT3DX_BENCH_LEN=<seconds>` shortens the races of a run started from the menu.
- The Switch's debug build (`build.py switch --debug`) does the same when there is a `bench.txt` beside the `.nro` or in its save folder; a number of seconds in it shortens the races. Without the file it records every race you drive.
- Both write `bench_<backend>.csv`, a line a frame, for `tools/compare_switch_perf.py`, and add the report to `bench_summary.txt`.

## 5. What was tested

On Linux by script (2026-12-30): whole runs, twice at full speed and once with two steps a picture, ended with every car in the same place. Stopping in a race and while loading, the save folder before and after, a time attack and a Local Multi race afterwards.

On one Android phone (Snapdragon 778G class, Adreno 642L, 2400 x 1080, 2026-12-30), the whole run and its report. 100 % scale, `ANTI-ALIASING` 2X, HD textures on:

| Race | FPS | 1% low | CPU | Wait for GPU | Game speed |
|---|---|---|---|---|---|
| `STORY 111` | 43.7 | 36.9 | 5.3 ms | 22.5 ms | 100 % |
| `12 CARS` | 46.9 | 39.9 | 10.1 ms | 21.4 ms | 100 % |
| `4 VIEWS` | 21.0 | 17.6 | 10.6 ms | 48.9 ms | 70 % |

The GPU is the limit in all three. A second run with HD textures off gave nearly the same: 44.7, 47.2 and 20.8 FPS. Textures cost memory, and here the number of pixels counts.

A third run with `SCREEN RESOLUTION` 50 % (Android's own row, 1200 x 540, the HUD smaller too), HD textures off, the rest the same:

| Race | FPS | 1% low | CPU | Wait for GPU | Game speed |
|---|---|---|---|---|---|
| `STORY 111` | 114.4 | 87.3 | 3.4 ms | 9.1 ms | 101 % |
| `12 CARS` | 105.8 | 86.5 | 6.8 ms | 9.0 ms | 100 % |
| `4 VIEWS` | 52.8 | 42.4 | 11.5 ms | 20.5 ms | 100 % |

A quarter of the pixels gives 2.2 to 2.6 times the FPS. The GPU is still the limit.

In the first two runs `RESOLUTION SCALE` still changed only the story race. Since then it works in the other two as well ([`LOCAL_MULTIPLAYER.md`](LOCAL_MULTIPLAYER.md) §2). `RESOLUTION SCALE` below 100 % is not measured on a phone yet.

On a Switch, handheld (1280 x 720, 2026-12-30), `RESOLUTION: LOW`:

| Race | FPS | 1% low | CPU | Physics a step | Game speed |
|---|---|---|---|---|---|
| `STORY 111` | 60.0 | 59.9 | 3.1 ms | 1.6 ms | 100 % |
| `12 CARS` | 60.0 | 59.9 | 9.8 ms | 7.2 ms | 100 % |
| `4 VIEWS` | 60.0 | 59.9 | 9.5 ms | 3.0 ms | 100 % |

Not one of about 2600 frames in each race was under 57 FPS; the screen's 60 Hz is the limit.

Not tested yet: leaving the app on Android, Switch docked, Windows, macOS.

Not built: a single overall score, a choice of races, a long run for heat, comparing two reports in the game, uploading.
