# Testing

## Test hooks of the player

Set as environment variables (they do nothing unset, and silence the sound unless `MT3DX_AUDIO` is set):

| Variable | What it does |
|---|---|
| `MT3DX_LOG=1` | log to stderr as the player runs (frame lines, the versus' events) |
| `MT3DX_STAGEFX_LOG=1`, `MT3DX_STAGEFX_PIN`, `MT3DX_STAGEFX_FWTEST`, `MT3DX_LAMPTEST`, `MT3DX_NO_FIREWORKS`, `MT3DX_NO_SMOKE`, `MT3DX_SMOKETEST`, `MT3DX_ORVISTEST`, `MT3DX_ONCOMER`, `MT3DX_ONCDBG` | the moving scenery's (`docs/STAGEFX.md`) |
| `MT3DX_AUTOSTART=n` | press START each second from n seconds on |
| `MT3DX_GOTO=n` | after START go straight to menu screen n (the `MENU_` enum in `src/menu.h`; 36 is the versus' lobby, 17 the story's tuning screen), with `MT3DX_OWNSEL=<n>` the card in hand |
| `MT3DX_SCRIPT="screen:step;..."` | steps by screen: `@OK`, `@DOWN`, `@LEFT`..., or a tap `x,y`; a `+` repeats until the screen changes (`platform/sdl2/main_sdl.c`) |
| `MT3DX_SHOT=s,s` `MT3DX_SHOT_DIR=dir` | the frame as `shot_<s>.ppm` at those seconds |
| `MT3DX_BUSY_SHOT=1` | each picture of the page shown while DLC packs are unpacked, as `busy_<n>.ppm` in `MT3DX_SHOT_DIR` (with `MT3DX_DLC_DIR` on a folder with copies of archives) |
| `MT3DX_AUTOQUIT=s` | leave after s seconds |
| `MT3DX_BLACK=n` | the PC player's BLACK LEVEL (0..10) for this run, whatever the option says |
| `MT3DX_SHAKE=n` | the CAMERA SHAKE (0..10) for this run, whatever the option says |
| `MT3DX_SRGB_KEEP=1` | (Windows) leave the driver's `GL_FRAMEBUFFER_SRGB` as it is, to compare pictures with and without the game switching it off |
| `--angle` (or `MT3DX_NOGL=1`) | (Windows) use the bundled ANGLE instead of the driver's OpenGL ES: the log says "window made through EGL". `MT3DX_NOGL=1` or `2` | (Windows) skip the first window attempt to test the fallback: 1 goes on to the bundled ANGLE, 2 also hides it to see the "no OpenGL ES" message box |
| `--native-gl` (or `MT3DX_NATIVE_GL=1`, or a `native-gl.txt` beside the exe) | (Windows) keep the driver's own OpenGL ES, as OPTIONS > DISPLAY > GRAPHICS API > OPENGL does (every card starts on ANGLE otherwise; a build with `WMMT_NO_AUTO_ANGLE=1` never does by itself) |
| `ANGLE_DEFAULT_PLATFORM=vulkan` or `d3d11` | (Windows) ANGLE's backend for this run, over the GRAPHICS API option; the log's `GRAPHICS API:` line says what it got. Vulkan needs the bundled `vulkan-1.dll` beside the exe (ANGLE does not look in System32) |
| `MT3DX_INTERP=0\|1` | force smooth motion off or on for this run (it is otherwise on for a screen that is not 60 Hz and in every versus race, unless OPTIONS > DISPLAY > MOTION INTERPOLATION is off) |
| `MT3DX_FAKE_HZ=n` | (PC player) run as on an n Hz display without one: no vsync, paced in software to n frames a second, smooth motion on in races (40 shows a slow screen, 144 a fast one). `MT3DX_INTERP_LOG` buffers its output for this, as a line a frame to an unbuffered stderr cost 20 ms |
| `MT3DX_STORY_N=<n>` | the story's rival select plays episode n (0 the first; "chapter 103" is 102) whatever was chosen: with race_run.ps1's story path, a given race's course, rivals and stage effects (`WMMT_PILOT_BIAS=0.15` gets episode 102's self-driving car past the truck it sticks behind) |
| `MT3DX_FULLTUNE=1` | the race's car fully tuned and balanced (power 17, handling 17), whatever the card has: a self-driving test car that keeps up; 10 to 24 sets that power level |
| `MT3DX_VWHEEL="<s>:AX<n>=<v>;<s>:B<n>"` | a virtual steering wheel, its forces logged (`docs/INPUT.md`, "The virtual wheel") |
| `MT3DX_KMLOG=1` | a race's km left, the car's place and the clock every second (`km:` lines): to find when a run reaches a given point, for `MT3DX_SHOT` and `MT3DX_SHOT_BURST` |
| `MT3DX_NOCULL=1` | every map chunk drawn whatever its distance and the view: two runs of the same self-driving race, with and without, show whether something is missing because of the culling |
| `MT3DX_NO_FLARE=1` | without the night maps' fake bloom (render.c render_flare, the arcade's clFlare), whatever GRAPHICS > NEON GLOW says, to compare; the log's `render_flare:` line says which buffers it made |
| `MT3DX_NOCORE=1` | the maps' blended scenery (trees, power towers, fences, frosted walls) without its solid core pass: drawn in the old way, all blended in pack order, to compare |
| `MT3DX_HQ_STEP=<s>:<level>[,<s>:<level>...]` | render_hq's level (0 to 9: the frame's size, MSAA, bloom, NEON GLOW, the last frame's reflections; `src/render.c` HQ_LEVEL; on a Mali or with DYNAMIC RESOLUTION off 0 to 4, effects alone, HQ_FX) set at the race's second s, as the frame rate's governor does on a slow device: what changes on screen when it steps (Android: in test.env) |
| `MT3DX_GOV_SLOW=<s>` | the frame rate's governor counts every race frame slow until second s, so it steps down (the perf log's `render_hq level` lines), then back up once the frames are fine again (20 s a step). In a local race too, where only the size changes |
| `MT3DX_NOBREAK=1` | a 60 Hz race that falls into catch-up (a frame late, the next running two steps and late again) stays there, as before: without the one-step frame that gets it back to 60 (the log's `frame rate: ... one step this frame`) |
| `MT3DX_HK_ARROW_SPEED=x` | Hakone's arrow boards' chase at x times the rate of its keys in the arcade's file (0.1 s a step); 0.5 by default, as 1 looked far too fast. The log says the rate |
| `MT3DX_STORY_KM=<km>` `MT3DX_STORY_WIN=1\|0` | a story race of this many km, and its result forced to a win (or a loss), to see the end sequence: the result, the tuning points, the tuning work, the mileage |
| `MT3DX_STORY_UNITS=<n>` | the units of the story's tuning gauge a win earns (20 fills it, and the tuning screen, the tuning work and the mileage tally follow) |
| `MT3DX_STORY_STREAK=<n>` | the story win streak shown with a won (cleared) episode: 2 to 99999 shows the result's "N WINS" |
| `MT3DX_OWNSEL=<n>` | the card in hand is this garage car when a race starts with none (the mileage counts for it) |
| `MT3DX_VSPAUSE=<n>` | a versus race is paused at its frame n and left after 10 s (the pilot drives the car meanwhile: the log's `versus: paused, the pilot drives...` and `the pause is left` lines) |
| `MT3DX_AUTOPILOT=<from> <to>`, `MT3DX_SPEEDLOG=1` | the pilot drives the car between those seconds of the race (`1`: all the time); the log gets the speed each second |
| `MT3DX_AUTOCENTER=<n>` | `STEERING AUTO-CENTER` at n (0..10) for this run |
| `MT3DX_CRASHTEST=<s>`, `MT3DX_NO_CRASHLOG=1` | (PC) crash after s seconds, to see the report at the log's end; no report |
| `MT3DX_NO_MODS=1`, `MT3DX_MAKE_MODS=1` | ignore the `mods` folder; make it in the game folder, as Android and Switch do |
| `MT3DX_FILE_LIST=1` | `EXTRAS > MODS` lists the files of `mods/files/` where it would open a file window, as on the Switch |
| `MT3DX_RANK_TEST=<ms>` | a run of this time on course 0 is added as the player's own through the code a finished run takes (docs/RECORDS.md): it shows in the ranking and in `records/my-times.rec`; `MT3DX_RANK_TEST_CAR=<text>` makes it the first car whose name has the text (the Supra by default) |
| `MT3DX_RANK_DEMO=<n>` | the attract mode's ranking opens on round n's course (`ORDER_TO_COURSE`'s place; 8 Nagoya, 9 Osaka); the log names its id, slot and rows. With `MT3DX_SCRIPT='3:@OK'` the boot skips to the title, the ranking follows |
| `MT3DX_TA_START=<area>,<mm>` | the time attack starts at that area and distance, its goal 2 km on: where a road runs, how long an area is (the log names it) |
| `MT3DX_RANK_TEST_SLOT=<n>` | with `MT3DX_RANK_TEST`, the test run goes to that ranking slot (15: Hakone Outbound, the port's own) |
| `MT3DX_CARD_TEST=<ms>` `MT3DX_CARD_TEST_COURSE=<n>` | the open save's course 0 best (or course n's: 12..15 issue 73's four, kept in `best` lines after the car lines) is read (and logged), then set to this time and kept in `records/card<n>.dat`: a second start reads it back |
| `MT3DX_MENUPROF=1\|2\|3` | logs what a menu frame's time went to (loading, the wait for the graphics card, drawing): 1 the frames over 12 ms, 2 every loading step too, 3 every frame |
| `MT3DX_LOADER_THREAD=0\|1` | (the macOS player has it on by default; the others off) the loading thread: loads the cars and tracks in the background while you browse (fewer hitches in races, a slower first load). The macOS DEBUG OPTIONS has a BACKGROUND LOADING row; this and `--loader-thread` win over it |
| `MT3DX_WARPTEST=<n>` | the car is put back at its first point at the race's frame n, at its speed, as a cutscene's restart does: the gear must stay (issue 41) |
| `MT3DX_SKLOG=1` | the first-person lock's state every 6th step (`sk:` lines): where the arcade's camera is against the car (off), the lock's rest place, how far off and how rolled the view is (smooth motion's roof view only). A 10-in-a-row run `MT3DX_SCRIPT='10:@RIGHT;10:@OK;0:@OK+'` with `MT3DX_GOTO=10 MT3DX_ROOF=1 MT3DX_INTERP=1` shows the rival introductions' restarts |
| `MT3DX_VSBOXTITLE=<id>` | every other player's box in a versus race shows this title (17 is a two-line one: "Memories/with my Father") |
| `MT3DX_TITLE=<id>` | the race plate shows this title (1781 is the Japan build's 連荘キング: its キ and グ were the ones to draw wrong) |
| `MT3DX_INTERP_LOG=n` | log n frames of a race from its 120th: the frame's length, the time it moved the picture by, the steps run, the blend, the drawn car's and camera's place and the eye-to-car distance |
| `MT3DX_FRAMELOG=n` | (PC player) every race frame's length and where it went (the app's frame, the swap, the hold), n frames from the 600th; `MT3DX_HITCH=<ms>` logs each frame that took longer, and every 600 frames a `frames:` summary (the frame rate, the longest frame, the swap's and the hold's average: a swap of most of a refresh every frame is a driver that waits for the screen), as DEBUG OPTIONS > FRAME-TIME LOG does with a limit of one and a half frames |
| `MT3DX_GPUTIME=1` | twice a second in a race a glFinish and how long the GPU took to catch up, with the speed and the radial blur; `MT3DX_FINISH=1` waits for the swap in smooth motion (it made things worse; FRAME PACING > GPU WAIT does it in every frame) |
| `MT3DX_GPU_SAMPLE=0` | no `gpu sample` in perf.log: its glFinish, in a frame that ran long anyway, made the next one late too (a hitch in pairs on the Retroid's low latency test) |
| Android: `MT3DX_LOWLAT=1` (test.env) | each frame waits for the next refresh (the Choreographer), so no frames queue ahead: a press is on screen about 15 ms sooner on a 60 Hz Retroid; each frame late by a refresh logs a `lowlat late:` line with its parts' times. `MT3DX_HINT=1` adds Android 13's performance hint for the game thread (the Retroid Pocket 5's has none: "HAL Support: false") |
| `MT3DX_LEAVE_AFTER=n` | leave a race for the menus after n seconds, as the pause menu's YES: several races in one run with `MT3DX_SCRIPT="0:@OK+;0:@OK+;..."` |
| `MT3DX_SHOT_BURST=<s>:<n>` | save n frames in a row from second s as `burst_<k>.ppm` (how motion looks frame to frame) |
| `MT3DX_CAMTOGGLE=<n>` | presses the camera key at the race's frame n (with `MT3DX_INTERP_LOG` to see the view change frame by frame) |
| `MT3DX_FAKE_AMD=1` | (Windows) act as if the card were an AMD one: the player starts again on ANGLE, and the new log (the old one is `log-prev.txt`) says "ANGLE chosen automatically". No effect now: every card starts on ANGLE, and one asked onto the driver's own OpenGL ES is not checked |
| `MT3DX_NOREADY=1` | a `MT3DX_VSAUTO=join` player does not click READY |
| `MT3DX_CALLTEST=km` | show the "Remaining km" callout (3 or 5) at a race's start and again every 4 s |
| `MT3DX_DRAG=<s>:<x>,<y>,<x2>,<y2>[,<ms>];...` | a left-button drag (a swipe) from one place to the other at those seconds, in window pixels (a hidden window is 1600x1200, or `--size`), taking that many ms (else all in one frame): lists scroll by it, card strips step |
| `MT3DX_AUTODRIVE=1` `MT3DX_AUTODRIVE_KMH=n` | hold the accelerator in a race (below n km/h) |
| `WMMT_PILOT=1` `WMMT_PILOT_BIAS=x` `WMMT_PILOT_LOG=1` | the arcade's own pilot steers (with `MT3DX_AUTODRIVE`); BIAS adds a steady steering offset (about -0.05 or 0.05) to hug a lane and clear the centre dividers; LOG prints the pilot's numbers every 2 s |
| `MT3DX_FR_MAP=<map>[,<spawn>[,<night>]]` | with `MT3DX_GOTO=60` (Open Free Roam), launch that map once: 0..4 the stock cities, 5.. the DLC maps in the DLC MAPS order; spawn is the pack's spawn index |
| `MT3DX_CMAP_LOG=[n]` | custom maps: the car every n frames (default 30). NATIVE: `cmap_nat:` lines with the position, yaw, body pitch/roll in degrees (`pr=`), speed, on-ground flag, surface, wall flag and the four wheels' ground (`wh=`), plus `cmapphys: placed` and `cmapphys: wheels` (the layout) lines; CLASSIC: `cmap_tel:` lines. Open Roam on a stock city: `roam:` lines (position, yaw, speed, area, km left, wall flag, traffic and oncoming cars shown) |
| `MT3DX_CMAP_HITLOG=1` | NATIVE custom-map physics: every wall face tested (`wseg:` its slice, height and the ground at its foot) and every push out of one (`chit:`) |
| `MT3DX_CMAP_AT=<x>,<y>,<z>,<yaw>` | custom maps: start there instead of the spawn, in the manifest's units (metres, degrees), e.g. the big test map's jump ramps: `MT3DX_FR_MAP=8,2 MT3DX_CMAP_AT=1800,12.9,2541,270` |
| `MT3DX_CMAP_STEER=<steer>[,<from s>[,<for s>]]` | custom maps and Open Roam: a steady analog steer (-1..1) from that many seconds of driving, for that long (with `MT3DX_AUTODRIVE`) |
| `MT3DX_CMAP_CLASSIC=1` | custom maps use the CLASSIC (projected) physics whatever GAMEPLAY > CUSTOM MAP PHYSICS says |
| Android: `VKGL_MALI=1` `MT3DX_FAKE_LOST=<frame>` (test.env) | the Vulkan layer as on a Mali GPU (issue 117); the GPU taken as lost at that frame: the message, then the fixed resolution at the next start (delete `gpu_lost` after) |
| Android and Switch: `test.env` in the save folder | `KEY=VALUE` lines set as environment variables at start (`MT3DX_AUTODRIVE`, `MT3DX_AUTODRIVE_KMH`, `WMMT_PILOT*`); on Android the menus are driven with `adb shell input gamepad keyevent`. The Switch reads only the game's own hooks: `MT3DX_SCRIPT`, `MT3DX_SHOT`, `MT3DX_AUTOQUIT` and the other hooks of the PC player do nothing there. Delete the file after a test: it makes the car drive itself |
| `MT3DX_VSAUTO=host[:n]\|join` | host a LAN game and start it once n machines are in, or join the first found |
| `MT3DX_VSAWAY=<k>:<s>:<s>[:<car>]` | a joined versus player goes out of the lobby (k 1 CHANGE CAR, 2 CUSTOMIZE CAR) after the first number of seconds there, and back after the second; CHANGE CAR takes garage car `<car>` (1..). `MT3DX_VSAUTO=join` readies only after it. With `tools/test/vs2.ps1 -SaveFrom <a save with cars> -Client 'MT3DX_VSAWAY=1:3:8:2'` the host waits for it (the log's `versus: CHANGE CAR from the lobby` and `back in the lobby`) |
| `MT3DX_CARPICK=<text>` | the race is driven in the car whose name has this text (its first colour), whatever the card in hand is: `FD3S`, `SE3P`, `Lancer`, `3.8RS` (the log's `test: the race's car is` line); a versus profile names it too, so a test player enters the lobby in it |
| `MT3DX_CARPICK_COLOR=n` `MT3DX_CARPICK_CC=n` `MT3DX_CARPICK_AERO=n` | with `MT3DX_CARPICK`: its colour n, special colour n (1..10, 0 none) and aero set n (0..3). The last two are the card slot's and stay in the save: use a copy |
| `MT3DX_CUTTEXT=<id>` | every story in-race line shows `tools/storycut_texts.txt`'s text id (190: a three-row line, to check where it sits) |
| `MT3DX_LOCAL_TEST=4:cpu_bench` with `MT3DX_AI_LOG=1` | a race of four CPU drivers, an `ai_bench` line each every 5 s; what is in it: [`AI_NPC.md`](features/AI_NPC.md) §7 |
| `MT3DX_BENCH_LEVELS=a,b,c,d` | their levels, 0 EASY to 4 ACE (else EASY, NORMAL, HARD, ACE); with `4:npc_race` too, whose first seat is yours |
| `MT3DX_LOCAL_TEST=4:watch` | the same four in a watched race (SPECTATE), at the clock's speed |
| `MT3DX_BENCH_BOOST=0\|1` | VERSUS BOOST of that race (else off in `cpu_bench` and `watch`, on in the others) |
| `MT3DX_BENCH_ME=<level>[:<tune>]` | with `4:npc_race` and `MT3DX_BENCH_LEVELS`: a CPU driver in your seat, with that tune (power + handling, 0 to 34) |
| `MT3DX_WATCH=<car>[:<mode>[:<moving>]]` | what the Free Cam follows from the race's frame 300 on: the car (0 is 1P) and the camera (numbers as `MT3DX_FREECAM`). With `4:watch`, or `4:npc_race` and `MT3DX_FREECAM`. Moving 0 leaves the scene frozen |
| `MT3DX_LOCAL_PICK=0\|1` | with `MT3DX_LOCAL_TEST`: `COURSE` and `CPU CARS` / `RIVAL CARS` both on CHOOSE (1) or RANDOM (0). `4:npc_setup` opens NPC Versus' page. 1P's keys in these menus: `56:@K13` and so on (`docs/INPUT.md`) |
| `MT3DX_LOCAL_TEST=12:<mode>` | the first number is the cars in the race, 2 to 12 (Lite: 4), for every mode here |
| `MT3DX_LOCAL_TEAMS=<n>[:first][:apart]` | with `MT3DX_LOCAL_TEST`'s races: that many teams, won by the first car, the people apart ([`TEAM_BATTLE.md`](features/TEAM_BATTLE.md)) |
| `MT3DX_LOCAL_GRID=1`, `MT3DX_LOCAL_PARTS=1` | with `MT3DX_LOCAL_TEST`'s races: a random start order, random parts (else the fixed order and stock parts) |
| `MT3DX_LOCAL_MODS=1` | with `MT3DX_LOCAL_TEST`'s races: every seat in a car from a pack (DLC), one after the other. `owngears 1` at the end of the save's `option` file: with their own gears |
| `MT3DX_LOCAL_LOAD=1` | with `MT3DX_LOCAL_TEST`'s races: the course's page and the cars coming in first, as in a real game. The log says how long the loading took and the longest frame (`local mp: loaded`, `local mp: race set up`) |
| `MT3DX_PAUSE_TEST=<1..4>[:<k>]` | a local race paused by that player after a second; k decides 0 CONTINUE, 1 RESTART, 2 EXIT. `0:<k>` decides after the race (0 NEW RACE) |
| `MT3DX_LOCAL_HUMANS=n` | with `MT3DX_LOCAL_TEST=4:setup`: HUMAN PLAYERS on that page (0 to 4); with `12:cpu_split`: the humans in that race |
| `MT3DX_BENCH_RAMP=n` `MT3DX_BENCH_ZONE=1` `MT3DX_BENCH_KM=n` `MT3DX_BENCH_SEED=n` | that race: its start (0 to 21), at night, its length, the same drivers again |
| `MT3DX_TESTS=1`, `all` or `auto` | the test version's list of tests; `all`: also those not open on this device; `auto`: every open one once, with nobody there ([`TEST_VERSION.md`](dev/TEST_VERSION.md)) |
| `MT3DX_BENCH_FAST=n` `MT3DX_BENCH_SECS=n` | n steps a picture, so faster than the clock (60 works); it ends when every car is in, or after that many seconds of race |
| `MT3DX_BENCH_AUTO=<seconds>` `MT3DX_BENCH_BACKEND=<name>` | the benchmark at the start, that many seconds a race (0: all of it), then the game quits; `bench_<name>.csv` and `bench_summary.txt` in the save folder ([`BENCHMARK.md`](features/BENCHMARK.md) §4) |
| `MT3DX_BENCH_LEN=<seconds>` | a benchmark started from its page (`MT3DX_GOTO=71 MT3DX_SCRIPT="71:@OK"`) with races this short |
| `MT3DX_PAUSEAT=<n>[:<k>]` | the pause pressed at a race's frame n; k 0 CONTINUE, 1 RESTART, 2 EXIT decided 3 s later, 10 + k chosen and left up (for screenshots); none: it stays up |
| `MT3DX_FREECAM=<n>[:<mode>[:<moving>[:<hidden>]]]` | the Free Cam opened at a race's frame n (Full, a race of one's own): mode 0 free, 1 orbit, 2 follow, 3 driven, 4 trackside, 5 drone, 6 FPV, 7 mount, 8 chase car, 9 helicopter, 10 tripod, 11 path, 12 director, 13 showcase; moving 1 runs the scene (it starts frozen); hidden 1 hides its controls. `MT3DX_FREECAM_AUTO=1\|2` sets AUTO to PILOT or CPU (needs moving 1 and a stock road). Shots: `docs/features/CAMERA_MODES.md` §5 |
| `MT3DX_REPLAY=<frame>[:camera[:seconds]]` / `MT3DX_REPLAY_LEAVE=<n>` | the replay ([`REPLAY_SYSTEM.md`](features/REPLAY_SYSTEM.md)) opened at a race's frame (Full, a race of one's own, 2 s or more recorded): camera as `MT3DX_FREECAM`'s mode; paused at that second; `_LEAVE` presses EXIT n frames after it opened |
| `MT3DX_FREECAM_PHOTO=<n>` / `MT3DX_FREECAM_REC=<a>:<b>` | with the Free Cam open: take a photo n frames after it opened; start recording at frame a and stop at b. Files land in `<save>/captures/photos\|videos` (use a copy of the save). |
| `MT3DX_TIMER=0\|1` | TIME LIMIT for this run, GAMEPLAY's and versus' own (0: the time held at 999; a versus host's goes to every player: the log's `race: TIME LIMIT off`) |
| `MT3DX_ALLOUT=0\|1`, `MT3DX_VSTRAFFIC=n` | a versus host's GO ALL OUT; its traffic: 0 none, 1 ARCADE, 2 LIGHT, 3 NORMAL, 4 HEAVY, 5 EXTREME (every player's log has `versus: no traffic` or `versus: traffic density`) |
| `MT3DX_VSKM=n` | a versus race of n km (short, to test the flow) |
| `MT3DX_VS_LOADSLOW=<s>` | this machine loads a versus race s seconds late, so the others wait for it (`tools/test/vs2.ps1 -Client 'MT3DX_VS_LOADSLOW=5'`) |
| `MT3DX_NETLOG=1`, `MT3DX_NET_LAG=ms` | the netcode's measurements; an artificial lag on received packets |

## Versus on one PC

`tools/test/vs2.ps1` starts two or three players on this PC (a host and clients that drive themselves), logs and screenshots in
`build/test-runs/<name>-<role>`:

```powershell
powershell -File tools\test\vs2.ps1 -Players 2 -Km 1 -Quit 150 -Shots '60,90'
```

Per-player variables go in `-Host_` / `-Client` / `-Client2` (`'MT3DX_AUTODRIVE_KMH=120;MT3DX_AUTOQUIT=60'` to have one slow down or leave).
`-Players 1 -Expect 2` waits for a second machine (another PC or a Pi) to join. Do not rebuild the player while a test runs (the file is in use).

## The C tests (`test/`)

Desktop programs that exercise the physics and the story's start without a window: `physics_sweep.c` (every car on three courses),
`story_start_test.c`, `story_rival_race.c`, `rival_test.c`, `ten_test.c`, `vs_test.c`, and `hudshot.c` / `menushot.c` (screenshots through a stub GL).
They are built by hand against `src/` (see the head of each file) and need the generated sources.
`ai_path_test.c` (the CPU drivers' path search and the Free Cam's camera car on made-up roads) needs neither game data nor generated sources.
`dlc_test.c` and `wpk_test.c` check that damaged packs, collision files and models are refused or harmless.
`dlc_many_test.c` installs up to 1,010 car packs: all are listed, 1,000 are in use (a car in the garage before the others), the log names the rest. It needs no game data.

`s3mod_test.c` checks the mods' files ([guide](features/MODS.md)) and needs none of the game's data: a mod of each type goes out and comes back the same, and damaged or changed files, names that lead out of their folder and liveries with a broken seal are refused.

`carsound_test.c` checks the other cars' engines and the followed car's place by the mixer's own output: side, distance, `OTHER CARS` at 0, whose tyres are heard.

`song_test.c` checks the songs of music packs: the same song in every kind of file has to come out as an `.ogg` as long, as loud and at the same place, and thousands of damaged ones must not crash the player. Its head says how to make the songs with `ffmpeg`. With `-DTOOGG_WRITER` it checks the writer Android uses.

`vkgl_test.c` checks Android's Vulkan layer on a PC: a texture that is painted and gets its smaller copies in the same frame, as a livery does.

`freecam_test.c` checks the Free Cam's cameras and its screen without the game: the same flight at 30, 60 and 144 pictures a second, the drones' weight, the path, DIRECTOR, a car that jumps, every button by touch, pad and keyboard, that no two buttons share a place or stand too close, the camera car, walls, and SHOWCASE.

`camhit_test.c` checks what the cameras cannot pass through in a made-up room; with a map's file named (`output/data/tokyo.wpk`) also how long reading it takes.
