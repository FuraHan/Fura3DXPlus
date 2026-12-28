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
| `MT3DX_GOV_SLOW=<s>` | the frame rate's governor counts every race frame slow until second s, so it steps down (the perf log's `render_hq level` lines), then back up once the frames are fine again (20 s a step) |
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
| Android: `test.env` in the save folder | `KEY=VALUE` lines set as environment variables at start (`MT3DX_AUTODRIVE`, `MT3DX_AUTODRIVE_KMH`, `WMMT_PILOT*`); the menus are driven with `adb shell input gamepad keyevent`. Delete the file after a test: it makes the car drive itself |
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
| `MT3DX_WATCH=<car>[:<mode>]` | what the Free Cam follows from the race's frame 300 on: the car (0 is 1P) and the camera (numbers as `MT3DX_FREECAM`). With `4:watch`, or `4:npc_race` and `MT3DX_FREECAM` |
| `MT3DX_LOCAL_PICK=0\|1` | with `MT3DX_LOCAL_TEST`: `COURSE` and `CPU CARS` / `RIVAL CARS` both on CHOOSE (1) or RANDOM (0). `4:npc_setup` opens NPC Versus' page. 1P's keys in these menus: `56:@K13` and so on (`docs/INPUT.md`) |
| `MT3DX_LOCAL_HUMANS=n` | with `MT3DX_LOCAL_TEST=4:setup`: HUMAN PLAYERS on that page (0 to 4) |
| `MT3DX_BENCH_RAMP=n` `MT3DX_BENCH_KM=n` `MT3DX_BENCH_SEED=n` | that race: its start (0 to 21), its length, the same drivers again |
| `MT3DX_BENCH_FAST=n` `MT3DX_BENCH_SECS=n` | n steps a picture, so faster than the clock (60 works); it ends when every car is in, or after that many seconds of race |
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

`s3mod_test.c` checks the mods' files ([guide](features/MODS.md)) and needs none of the game's data: a mod of each type goes out and comes back the same, and damaged or changed files, names that lead out of their folder and liveries with a broken seal are refused.

`song_test.c` checks the songs of music packs: the same song in every kind of file has to come out as an `.ogg` as long, as loud and at the same place, and thousands of damaged ones must not crash the player. Its head says how to make the songs with `ffmpeg`. With `-DTOOGG_WRITER` it checks the writer Android uses.

`vkgl_test.c` checks Android's Vulkan layer on a PC: a texture that is painted and gets its smaller copies in the same frame, as a livery does.

`freecam_test.c` checks the Free Cam's cameras and its screen without the game: the same flight at 30, 60 and 144 pictures a second, the drones' weight, the path, DIRECTOR, a car that jumps, every button by touch, pad and keyboard, that no two buttons share a place or stand too close, the camera car, walls, and SHOWCASE.

`camhit_test.c` checks what the cameras cannot pass through in a made-up room; with a map's file named (`output/data/tokyo.wpk`) also how long reading it takes.

## Manual checklist (step and expected output)

Rule: every new feature adds its entries here (a numbered step and what you should see), and says which platform it needs. Items marked **HW** need Switch or Android hardware.

### Replay (v1.3.2)
Setup: PC, a time attack or story race (the `REPLAY` pill needs 2 s of recording).

| # | Step | Expected |
|---|---|---|
| R1 | Race 10 s, pause (P / START), look at the pause menu | Two pills side by side: `FREE CAM` and `REPLAY`; left / right switches between them |
| R2 | Select `REPLAY`, press OK | Toast `REPLAY`; the race freezes at the start of the recording; bottom timeline `0:00 / 0:10`; on the left `PLAYING`, `1X`, `START` |
| R3 | Press `PLAYING` (or Space) | Becomes `PAUSED`; the picture stops; press again and it moves |
| R4 | Press `REPLAY SPEED` 3 times (pad: D-pad up / down) | `0.5X`, `1X`, `2X` in turn; the car moves slower / faster |
| R5 | Drag the timeline with the mouse (pad: D-pad left / right; keys `[` `]`) | The car jumps to that time; the clock on the bar follows |
| R6 | Press `START` (Home; pad: `LB` + `RB`, `FROM THE START`) | Back to `0:00` |
| R7 | Go through the cameras (F, or `X` and the D-pad) | All 14 of the Free Cam; `DRIVEN` as you drove; the car, tyres, rivals and traffic are all drawn |
| R8 | Leave (Esc / B) | The pause menu returns with both pills; CONTINUE resumes the race from where you paused, car state unchanged |
| R9 | Pause in the first 2 s of a race | No `REPLAY` pill |
| R10 | OPTION > GAMEPLAY: `REPLAY RECORDING` OFF, race, pause | No `REPLAY` pill |
| R11 | Restart the race (RESTART) and pause after 5 s | The replay shows only the new race (about 5 s) |
| R12 **HW** | Same as R1-R8 with pad and touch (tap the timeline) | Same results; no hang, no `rc: bad address` |
| R13 | Lite build | No `REPLAY` pill, no REPLAY RECORDING row |

### Replay in NPC Versus (v1.3.2)
Setup: Local Multi > NPC VERSUS, one human, a CPU rival, start the race.

| # | Step | Expected |
|---|---|---|
| N1 | Race 10 s, pause | `FREE CAM` and `REPLAY` pills |
| N2 | Open `REPLAY`, play, scrub | Your car and the CPU car both move as they did; tyres turn; lamps as before |
| N3 | Leave | The local pause menu returns; CONTINUE resumes the race with the CPU car where it was |
| N4 | Split-screen local multi (2+ humans) | No `REPLAY` pill (single-seat only) |

Headless: `MT3DX_AUTOSTART=1 MT3DX_LOCAL_TEST=2:npc_race MT3DX_REPLAY=330:3:2 MT3DX_SHOT=380 ...`; a software run needs several minutes to reach frame 330.

### QoL (v1.3.2)
| # | Step | Expected |
|---|---|---|
| Q1 | DEBUG OPTIONS > FPS COUNTER: cycle | `OFF`, `FPS`, `FPS + MS`; in a race the last also shows the frame time in ms right of the fps |
| Q2 | GAMEPLAY > SPEED UNIT: `MPH`, race | The arcade plate shows the speed x 0.62 with `MPH` in place of `km/h`; the touch HUD too |
| Q3 | Change the camera distance (`V`) on camera 1, then switch to camera 2 | Each camera keeps its own distance; restart the game, they are kept |
| Q4 | OPTION > `BACK UP SAVE` | Toast with the folder name; `<save>/backups/YYYYMMDD-HHMMSS/` holds the save's files and `records/`; after the 6th backup only the 5 newest remain |

### Gallery photos (v1.3.2) **HW**
| # | Step | Expected |
|---|---|---|
| G1 | Switch, game run as an application: Free Cam, take a photo | Toast `PHOTO SAVED TO THE GALLERY`; the photo is in the Album |
| G2 | Switch, run from the hbmenu applet | Toast `PHOTO SAVED (NOT IN THE GALLERY)`; the PNG is in `captures/photos` |
| G3 | Android 10+, take a photo | In the gallery under `Pictures/Fura3DXPlus` |

### Big DLC maps on Switch (v1.3.2) **HW**
| # | Step | Expected |
|---|---|---|
| D1 | Switch: FREE DRIVE > `big_map` | No crash; the car can drive at once, the map fills in around it over a few seconds; the log ends its load with `freeroam: the map is all uploaded (frame N)` |
| D2 | Switch: FREE DRIVE > `big_map_all` (the whole state) | The same; textures are not white |
| D3 | Switch: a stock city, then a big test map, then a stock city again | No crash, no white textures, no missing reflections |

### DLC courses (v1.3.3)
Pack the samples first: `python3 tools/pack_custom_course.py --make-sample fura_test_circuit.F3DLC` and `python3 tools/pack_custom_course.py --tier-a c1_sprint.F3DLC --id c1_sprint --name "C1 Sprint" --city tokyo --area 28 --start-m 1535 --length-m 3000`, then drop both in `dlc/` (Full edition).

| # | Step | Expected |
|---|---|---|
| C1 | PC: time attack > course select | A `DLC COURSES (2)` pill above TRAFFIC; UP or a click opens the `DLC COURSES` carousel. Lite has no pill |
| C2 | Carousel: both cards | `C1 Sprint` shows `TOKYO  3.0 KM`, `Fura Test Circuit` shows `TRACK  3 LAPS`; `NO TIME YET`. `TRAFFIC` pill only on the route; `TIME: DAY / NIGHT` on both |
| C3 | Launch `C1 Sprint`, drive to the goal | The arcade's time attack on that stretch. The name box over the minimap says `C1 Sprint`; `RECORD TIME` / `YOUR RECORD` are `-'--"---` on a first run (not C1's). The result page says `C1 Sprint`, the Total / Car type / Personal best times are this pack's (equal to the run on a first run), no `Ranking`. `dlc_times.txt` gets `c1_sprint <ms> 0`; the stock ranking and `records/` files are unchanged. A second run shows its best in the record boxes |
| C4 | Pause > RESTART on the route | The same route again (not the stock course) |
| C5 | Launch `Fura Test Circuit` | The car starts 15 m before the line; the arcade time attack boxes are up (`LAP 1 / 3` where "till goal" is, `TOTAL TIME`, `LAP TIME`, `RECORD TIME`); the timer starts at the line (0 until then) |
| C6 | Drive a lap | A gate toast per gate (`+0.34` / `-0.20` from lap 2), `LAP n  m'ss"mmm` at the line; the finished lap stays as a `LAP TIME` row, the lap in progress is the last row |
| C7 | Finish lap 3 | The race ends: the car's sound stops, the `FINISH` banner, then the stock result page (`Fura Test Circuit`, the pack's best times, a `SECTION n` row per lap, `TOTAL TIME`, `Maximum Speed`, the red record marks on a first or better run), then the menus (press OK). The game does not run on. `dlc_times.txt` has the total and best lap; the carousel card shows `BEST` |
| C8 | Drive the circuit backwards over the line, or skip a gate | The timer does not start / the lap is not counted |
| C9 | Pause > RESTART on the circuit | The car is back before the line, the timer cleared, the stored best kept |
| C10 | **HW** Switch and Android: C1 to C9 with touch and pad | The pill and the carousel respond to taps; the HUD strip is in the safe area; no stutter at gates |

### Upstream 1.3.0 sync (v1.3.4)
Screen ids for `MT3DX_*` hooks differ from vanilla: `MENU_TENCLR`, `MENU_GHOST`, `MENU_GHOST_GET`, `MENU_ONLINE_ASK`, `MENU_SERVERS`, `MENU_SAVEDATA` are 61 to 66 here.

| # | Platform | Step | Expected |
|---|---|---|---|
| U1 | All | Open VERSUS BATTLE | Three discs: LAN, SERVER BROWSER, DIRECT CONNECT; no NPC VERSUS |
| U2 | All, Full | Local Multi > NPC VERSUS, pick a car, race, then BACK from the setup screen | The race runs against the CPU; BACK returns to the Local Multi screen |
| U3 | All, Lite | Open the main menu and VERSUS BATTLE | No Local Multi and no NPC VERSUS; three discs |
| U4 | PC + PC | ONLINE SERVICES on, one side hosts PUBLIC, the other joins from the server browser | The lobby opens on both without port forwarding; the race runs |
| U5 | Switch | ONLINE SERVICES on, open SERVER BROWSER and Ghost Versus Battle | The server answers over HTTPS; no connection error |
| U6 | Switch + PC | Host on each side in turn over two different networks | Joins by room code; with hole punching blocked it falls back to the relay if the server gives one |
| U7 | All | Join by a DNS hostname, `IP:port` and an 8-character code | All three connect |
| U8 | Switch | Host with ZeroTier running, join from a ZeroTier PC | Connects as before (CROSSPLATFORM_NET §8) |
| U9 | PC, 3 instances | LAN race, SIGKILL one client before the Tonbori junction | The others keep racing; no `0.00 km` (CROSSPLATFORM_NET §9.3) |
| U10 | Android | ONLINE SERVICES on; SAVE DATA export and import | The server answers; the file picker saves and loads the save |
| U11 | All | Ghost Versus Battle offline: challenge a starter ghost and finish | The result screens show; coins and the card are kept after restart |

### Custom map minimap, sky and fog (`v1.3.5`, Full)

| # | Platform | Step | Expected |
|---|---|---|---|
| M1 | All | Free roam on the sandbox map, drive and turn | The minimap turns with the car; what is on your right in the world is right of the arrow |
| M2 | All | DLC course `Fura Test Circuit`, drive a lap | The next gate is orange on the map and changes as you pass it |
| M3 | All | A large local map pack with its own radar picture, drive from a spawn | The radar map lines up with the roads under the car |
| M4 | Switch, Android | The same with touch controls on | The window is not covered by a button and the frame rate holds on a big map |
| F1 | All | A map pack with `fog` and `sky_day` (Kit: **+ fog**) | The fog colour and distance and the pack's sky show; `FOG: OFF` removes the fog |
| F2 | All | Leave that map and start a city race | The city's own sky and fog are back |

### Track top speed (`v1.3.5`, Full)

| # | Platform | Step | Expected output |
|---|---|---|---|
| S1 | All | On a DLC track, pause and RESTART (or use the road reset) mid-race, then finish | The result page's top speed is what you really reached, never `999` |
| S2 | All | Fresh start, drive a DLC map with a rival's own car (Blackbird) | The car sits level and drives; no crash |


### Upstream 1.3.1 sync (`v1.3.6`)

| # | Platform | Step | Expected output |
|---|---|---|---|
| V1 | All | Main menu, choose EXTRAS, then CAR VIEWER | The disc and list show; a car is drawn on its background; BACK returns |
| V2 | PC | In the car viewer, right-drag and turn the mouse wheel | The car turns / moves and zooms |
| V3 | Switch, Android | In the car viewer, drag and tap the buttons | Every button answers touch; the pad / remote reaches all of them |
| V4 | All | OPTIONS > GRAPHICS and GAMEPLAY, move to the last row; on touch, swipe the list | The list scrolls; every row is reachable; the scroll bar and arrows show |
| V5 | All | Local Multi setup, Lab and Free Roam setup: move to the last row | The list scrolls to it; a tap picks the row shown; one more DOWN lights START / LAUNCH |
| V6 | All | GRAPHICS > RACE WHEELS off and on, then race | The arcade's wheels, or the detailed ones |
| V7 | 2 devices | In a lobby, the host opens a player's `...` menu: MAKE HOST, then KICK | The host moves and the lobby stays; the kicked player leaves; ping shows on each row |
| V8 | PC | `./card-import.sh` with a YACardEmu card, on a copy of `output/save/` | The car appears in the chosen save slot |
| V9 | Android phone | `bash setup-termux.sh` in Termux (and with `--lite`) | The APK builds, installs beside nothing else, and starts |

### Every button on a controller

Use the pad only: no touch, mouse or keyboard.

| # | Platform | Step | Expected output |
|---|---|---|---|
| PC1 | All (Full) | Game mode select: look at the pills, press UP, then BACK, then DOWN | Small arrows on `OPEN ROAM` (up) and `FREE DRIVE` (down). Each press only lights the pill; OK opens its area select; BACK there returns to the game mode select |
| PC2 | All (Full) | OPEN ROAM's area select: press UP, then OK | `DLC MAPS` lights, then opens. There DOWN lights `SPAWN`, the view button lights `TIME`, OK changes the lit one |
| PC3 | All (Full) | Time attack's course select with a DLC course installed: UP, OK, then DOWN and OK on a Tier A route | `DLC COURSES` lights, then opens; `TRAFFIC` lights, then turns ON and OFF |
| PC4 | All (Full) | EXTRAS > DLC MANAGER: LEFT / RIGHT, then OK on a pack | The filter tab changes; the pack turns ON / OFF |
| PC5 | Switch, Android | Free Cam from the pause menu: hold ZL, press ZR; then the same in a replay | With `MOUNT` on, the place changes once a press, in the replay too |
| PC6 | Android, Switch handheld (touch HUD) | TOUCH LAYOUT: OK, LEFT twice, OK, UP, a direction | `DONE` lights, then `+`; the size grows; UP goes back to moving the group |
| PC7 | All | FREE DRIVE, BACK on the area select, then a story race | The story's own distance, not 999 km |

### No built-in online server

| # | Platform | Step | Expected output |
|---|---|---|---|
| NS1 | All | With a fresh save, turn ONLINE SERVICES on and open CHANGE SERVER | The list is empty; only ADD SERVER and REMOVE SERVER show |
| NS2 | All | ADD SERVER, type a server's address, choose it; restart the game | It shows ONLINE under its own name and is still [SELECTED] |
| NS3 | All | REMOVE SERVER on the only server | The list is empty; the menu no longer shows CONNECTED |

### Fura3DXPlus Mini and icon ribbons (`v1.4.0`)

Marked tested by the maintainer, 2026-12-21.

| # | Platform | Step | Expected output |
|---|---|---|---|
| MI1 | Android | Install `Fura3DXPlus-Mini.apk` beside Full | Two apps; Mini is named `Fura3DXPlus Mini` and its icon has the `MINI` ribbon |
| MI2 | Android | First start, then check the app's storage size | Extraction finishes; about 1.9 GB in all, against 4.3 GB for Full |
| MI3 | Android | Race on Tokyo at night, then another city | No missing textures and no `rc: bad address`; far buildings and trees are slightly softer |
| MI4 | Android, weak device | Walk through the car select and the story menus | Menus are sharp; note any hitch when a screen first opens |
| MI5 | Android | Race a car with a vinyl | The vinyl shows on the body |
| MI6 | Android | Compare the time to start a race with Full | Not noticeably longer |
| MI7 | Android TV | Look at the launcher banner | The banner's icon has the ribbon |
| MI8 | PC | `tools/mini.py --scenery full`, then `--check`, then run the game on `output/mini/data` | `all good`; the game looks as it does on `output/data` |
| L-R1 | Switch | Build Lite and look at its home menu icon | The icon (default or custom) has the `LITE` ribbon |
| MI9 | Android, PC | Data made with `--scenery none --cars half --no-movies --bgm-kbps 64`: race in each city, visit car select, wait on the title | Road and walls complete, nothing floats, no crash without the videos |
| MI10 | Android | Install a `-noembed` APK fresh, copy its `-data.zip` over, open the app, IMPORT GAME DATA, pick the zip | Progress in MB, then the game starts; after deleting the zip and restarting it starts straight away |
| MI11 | Android | Press back in the file picker; pick a zip that is not game data; kill the app halfway through an import and open it again | The button stays, or an error says why; the import is offered again |
| MI12 | PC | In the Setup GUI pick MINI, then MICRO; keep the defaults, pick `Small APK + data zip`; build | Only Android is offered; the log shows `--scenery none --cars half --bgm-kbps 64 --ghosts 20 --no-movies --no-night --no-embed`; the APK and data zip appear and `Open output/` opens the edition's folder |
| MI13 | Android | Install the Micro small APK and import `Fura3DXPlus-Mini-data.zip` | It installs beside the other editions as `Fura3DXPlus Micro` (ribbon `MICRO`), imports, and shows Lite's menus only |
| MI14 | Android, PC | Mini data: start a night race (or a night course in Ghost Battle / Free Roam) in each city, with a clean install | It loads, the sky is the night sky, the road and walls are the day map's; no `cannot load` message |
| MI15 | Android, PC | Mini data: open Ghost Battle, race a rival in two areas | Rivals are listed and the chosen ghost drives the whole course |
| MI16 | Android, PC | Mini data: drive Tokyo, Osaka, Nagoya, Fukuoka and Hakone | Road, walls, fences and blob shadows draw, only softer up close; lane lines and guard rails stay sharp. If too soft, rebuild with `--roads full` |

### Upstream 1.3.2 sync (`v1.4.2`)

After updating the data (`setup.py --mode data`: the cars and the extras).

| # | Platform | Step | Expected |
|---|---|---|---|
| W1 | All | Story race, 10 outrun, NPC Versus | A pink arrow on the minimap for a rival near enough; none on an empty road |
| W2 | All, Local Multi | Race with 3 or 4 seats | Each seat's minimap shows the others, their arrows pointing the way they drive |
| W3 | All | Ghost Versus Battle | The ghost's arrow is green |
| W4 | All | GAMEPLAY > STORY DIALOGUE: INTROS ONLY, then OFF; a story race each; start the game again | INTROS ONLY: lines before the race, none in it. OFF: none. The setting is kept |
| W5 | **HW** Switch, Android, PC, web | KEY BINDINGS > RACE: bind SHIFT UP / DOWN to the right stick's up / down, race in MT | The cell says `R STICK UP` / `R STICK DOWN`; one push is one gear |
| W6 | The same, after W5 | Free Cam from the pause menu, EXTRAS > CAR VIEWER | The right stick looks / zooms, no gear changes |
| W7 | All, Gemballa data | Gemballa: the gull wing part (dress-up level 46) | The doors swing open on the change screen, shut once fitted |
| W8 | **HW** Switch, Android | Go through the car select quickly | Cars look right (lighting too), no longer stops than in `v1.4.1` |
| W9 | All | DIRECT CONNECT: the keyboard | A dash key beside back space |
| WIN1 | Linux / Windows, browser | Put the game window on half the screen (taller than 4:3), click a few menu buttons, drive, then make it wide again | The 4:3 picture sits in the middle with black above and below, clicks hit what is under the mouse; wide again it fills the window. The game no longer changes the size itself |

### CPU drivers (`v1.5.0`)

NPC Versus, 20 km or more, so that the race crosses splits. VERSUS BOOST off, unless the step says otherwise.

| # | Platform | Step | Expected |
|---|---|---|---|
| AI1 | All | 3 rivals, HARD, C1; stay behind the pack and watch the splits | They all go to the leader's side in time; none drives into the barrier |
| AI2 | All | The same on Hakone (up and down), Nagoya and Osaka | They brake before the hairpins and hold their line through narrow places. HARD and up touch a wall now and then, EASY and NORMAL more often; not all of them at the same place |
| AI3 | All | One race with rivals at EASY, NORMAL, HARD; one with HARD, EXPERT, ACE; a fully tuned car | All of them drive flat out on straights and in fast bends. The lower the level, the more often it clips traffic and runs wide. Each level is a clear step: HARD and EXPERT can be beaten, ACE is as strong as before |
| AI4 | All | Drive in front of an ACE at its pace, in the middle of the road, then hold one side. The same with an EASY | Neither brakes behind you. ACE pulls out, tries the other side when you cover it, and pushes when there is no way past. EASY tries too, less cleverly |
| AI5 | All | Come up behind an ACE and try to pass; then drive beside it near a wall | It moves in front of you and takes the inside of the bend; beside you it leans on you. EASY does neither |
| AI6 | All | Ram a CPU car into a wall at speed | It is thrown off, loses speed as you would, and drives on |
| AI7 | All | Watch a CPU that ends up behind or beside a traffic car; lead the race and choose a side at a split | It falls back within a second or so, goes round and is back at full speed, no crawling beside the car; the rivals go to your side |
| AI8 | All | Local Multi, 2 humans and 2 CPUs: `3P CPU LEVEL` EASY, `4P CPU LEVEL` ACE; then both RANDOM, race, RESTART, NEW RACE | Two paces in one race. RANDOM: no screen tells the level; RESTART keeps it, NEW RACE draws again |
| AI9 | All | Free Cam, scene running, AUTO: CPU, for two minutes in traffic | Smooth, no swerving, no crash |
| AI10 | **HW** Switch handheld, Android | Local Multi with 3 CPU seats, FPS COUNTER on | The same frame rate as in `v1.4.2` |
| AI11 | Two machines | LAN versus with the AI driver on the one that joins, to the results | It pulls out to pass the host as any other rival; it races to the end; both show the same places |
| AI12 | All | EASY, NORMAL and HARD rivals, 5 km, `VERSUS BOOST: ARCADE`: once with a stock or young garage car, once with a full tune | Both times a race: they stay in sight, and EASY can be beaten. The rivals' HP follows your car's |
| AI13 | All | The same race with `VERSUS BOOST: OFF`; then Local Multi with 2 humans, ARCADE and OFF | OFF: the gaps grow, and a car far behind gets no extra speed, a human's too. ARCADE: the car behind catches up |
| AI14 | Two machines | Host a LAN game with the rule `TRAFFIC` off and race it. Leave it, then start an NPC Versus race without closing the game | There is traffic in the NPC Versus race |

### Free Cam: new screen and cameras (`v1.6.2`, Full)

Time attack on any course: drive, pause, `FREE CAM`. The scene is frozen until `SCENE` is pressed.

| # | Platform | Step | Expected |
|---|---|---|---|
| FC1 | All | Look at the screen; then use the keyboard, a pad, a finger in turn | Groups at the top, scene buttons left, zoom at the bottom, record and shutter right. The keys on the buttons change with what you use; a help line shows for 5 s |
| FC2 | PC | `F` 14 times; `Shift` + `F` 4 times | Every camera once and back at `FREE`; then the first camera of each group |
| FC3 | Pad | `X`, D-pad, `A`; again `X`, `B` | The row opens, the orange one moves, the camera changes; the second time nothing changes |
| FC4 | **HW** touch | `FREE`: hold each arrow, two at a corner, `UP`, `DOWN`, `< TILT`, `TILT >`; drag the view with the right thumb at the same time | It moves as the arrows say, the view follows the thumb. Buttons large enough, none hit by mistake |
| FC5 | Pad, touch | `DRONE`: full forward, let go; then sideways, let go; turn while flying | Soft start, drifts on for 1 to 2 s and stops. Sideways the picture leans, the nose turns a little and comes back. **Tell how the weight feels** |
| FC6 | Pad | `LB` + `RB`, `DRONE STICKS: REAL`, `B`, fly; leave the game, start it, look again | Left stick climbs and turns, right stick flies. `REAL` is still set |
| FC7 | Pad, touch | `FPV`: throttle, bends, dive, let go | Always forward, leans into the bend, levels itself |
| FC8 | All | Scene running, `AUTO DRIVE: PILOT`: `MOUNT`, then its own button (`K`, `ZL` + `ZR`) 6 times | Front, front wheel, rear wheel, side, roof, rear; it leans with the car. Try a very low and a very high car: nothing of the body fills the picture |
| FC9 | All | The same with `CHASE CAR` and its button 4 times; then `HELICOPTER` | It drives over to each side without cutting; the helicopter follows late and smoothly |
| FC10 | All | `TRIPOD`, `TO THE CAR`, let the car drive past; `TRACKSIDE` | The tripod stands still and turns with the car. `TRACKSIDE` stays 6 to 8 s at a place, at any speed |
| FC11 | All | `PATH`: `ADD POINT` at 4 places; `SETTINGS`, `PLAY PATH`; again with 30 S; `DELETE LAST POINT` | One smooth way through the 4 places, in the time chosen |
| FC12 | All | Replay: `PATH`, pause at 3 moments and add a point at each, `START`, play | 3 marks on the timeline; the camera is at each place at its moment |
| FC13 | All | Replay: `DIRECTOR`, watch 30 s, `START`, watch again | A new shot every 4 to 8 s; the second time the same shots |
| FC14 | All | `HANDHELD: STRONG` with `FOLLOW` and `TRIPOD` | The picture sways like a camera in the hand; `OFF` stops it |
| FC15 | All | Photo and (PC) a video with each kind of camera | No button in the picture |
| FC16 | All | `HIDE UI`; tap twice (pad `Y`) ; `EXIT`, CONTINUE | The buttons come back; the race goes on with your own camera |
| FC17 | **HW** Switch handheld, Android | `HELICOPTER`, `FPV` and `DIRECTOR` with the scene running | Smooth, as with `FOLLOW` |
| FC18 | All | NPC Versus with 3 rivals, and `SPECTATE`: change the car with `MOUNT`, `CHASE CAR` and `TRIPOD` on | The camera is at the new car at once |
| FC19 | All | A stock road, `AUTO DRIVE: CPU`, `CHASE CAR`: `AHEAD`, `BEHIND`, `LEFT`, `RIGHT`, half a minute each | It drives like a real car and stays with yours. `LEFT` / `RIGHT` drop behind at walls and traffic and come back. Never inside your car for more than a moment. **Tell how it feels** |
| FC20 | All | `HELICOPTER` with the scene running, zoom in; for a minute under bridges and roads. Then SETTINGS, `COLLISION: ON`, the same again | The car stands still in the picture, no shaking. `OFF` (as it starts): the camera never jumps. `ON`: it comes down behind the car where something is over the road |
| FC21 | Pad, touch | SETTINGS, `INVERT STICK`: each of the four, with `DRONE` and `FPV`; leave the game and start it again | The stick turns the way it says, the mouse is not changed; the setting is kept |
| FC22 | All | `FREE`, `DRONE`, `FPV`: fly into the road, a wall, a building, a traffic car, at full speed and at an angle | It slides along and never goes through. **On Switch: no stutter when flying fast and far** |
| FC23 | All | `ORBIT` and `FOLLOW` with a wall or a pillar between the camera and the car | The camera comes closer, softly, and goes back out |
| FC24 | All | Stand still for 6 s on a road (and once with `B` / `SELECT`); watch for a minute; then accelerate | Black bars, a wide shot first with the car's name, then slow shots with soft fades. No wall fills the picture. The race's own camera is back at once |
| FC25 | All | `OPTIONS > GAMEPLAY > SHOWCASE CAR NAME: OFF`, again; then leave SAVE DATA with BACK | No name. The page scrolls to its last row, nothing crashes |
| FC26 | All | FC24 in split screen, one player standing and one driving; then `SHOWCASE` in the Free Cam, a replay and `SPECTATE` | The bars stay in that player's part. In a replay the same moment has the same shot |
| FC27 | All | `FREE`: SETTINGS, `COLLISION: OFF`, fly through a wall; change to `DRONE`; leave the game, start it, look again | `FREE` goes through, `DRONE` does not. Each camera still has its own setting |

### Spectator (`v1.5.0`)

LOCAL MULTI, `PLAYERS: 4P`, `HUMAN PLAYERS: 0`, `VIEW MODE: SPECTATE`, 10 km.

| # | Platform | Step | Expected |
|---|---|---|---|
| SP1 | All | Start it | The screens before the race are split; the race is one full picture behind `1P`, a line at the bottom with its place, speed and way left |
| SP2 | PC | `]` and `[` a few times; then `F` through the cameras; `[` `]` in each | The camera goes to the next / previous car at once, the sound with it; TRACKSIDE stands by the road; no jump back to an old car |
| SP3 | All, pad | The same with D-pad left / right and `X`; then hold `L3` and D-pad left | The car changes; with `L3` held the picture rolls instead |
| SP4 | **HW** Switch handheld, Android | Tap `CAR`, a group and a camera, `HIDE UI`; fly with both thumbs in DRONE | The same as with a pad; the picture runs smoothly |
| SP5 | All | `Tab` / `B` / `PAUSE`, then CONTINUE; again, then RESTART; again, then NEW RACE; again, then EXIT | It goes on where it was; the same race again from `1P`; new cars and course; back in the menus |
| SP6 | All | Watch to the end | It goes on until the last car is in, then asks for RESTART, NEW RACE or EXIT |
| SP7 | All | NPC Versus with 3 rivals: pause, FREE CAM, scene running, change the car, EXIT, CONTINUE | The rivals can be followed; afterwards you drive your own car with your own camera and sound |
| SP8 | All | Time attack: pause, FREE CAM | No `CAR` button, D-pad left / right tilts |

### Damaged DLC packs (`v1.5.2`, Full)

Seen on Linux by script: DP1 (when the game starts) and DP2 (with ten packs). Nothing ran on a phone or a Switch.

| # | Platform | Step | Expected |
|---|---|---|---|
| DP1 | All | Change some bytes in the middle of a copy of a `.F3DLC`, put it in `dlc/`, `EXTRAS > DLC MANAGER > RESCAN` | It is not in the list, the archive stays, and `log.txt` says `was not installed` and why. An older version of the pack still works |
| DP2 | All | Start with the packs you have; drive a map and a course | As in `v1.5.1` |
| DP3 | **HW** Switch, Android | Install a large map from its `.F3DLC` | It installs and opens; needs free space for a second copy while it unpacks |
| DP4 | PC | `IMPORT .F3DLC FILE` with a damaged pack, then with a good one | The first is refused, the second is installed |

### Super3DX+ 1.3.3 (`v1.5.1`)

Seen on Linux by script: UP1, UP2 (tap and hold), UP7 (two games on one PC), the picture of UP12, and only the pages of UP3, UP4, UP5 and UP10. The rest is not tested, and nothing ran on a phone or a Switch.

| # | Platform | Step | Expected |
|---|---|---|---|
| UP1 | All, pad | Time attack's course select: DOWN, OK; LEFT and RIGHT; BACK | `RANKING` lights, then the ranking of that course opens; the course changes; BACK returns to the cards |
| UP2 | **HW** Touch | Tap `RANKING`; BACK; then hold the chosen card for half a second; then swipe the cards | Both open the ranking; a swipe never does |
| UP3 | All | Story: choose a rival | The time and music select opens with the chapter's own choice; another choice is used in the race |
| UP4 | **HW** Touch | `TOUCH CONTROLS`: `SENSITIVITY` 3, then `CURVE` 10, then `AUTO-CENTER` 10; drive with the steering buttons | The buttons turn slower; the turn starts gently; the car straightens itself when you let go in a slide |
| UP5 | All, pad | Key bindings, AXES list: `STEERING AUTO-CENTER` 10; Local Multi with two people | It works for both players; a CPU drives as before; with a wheel it does nothing |
| UP6 | All | Two versus races (LAN) with many wall and car contacts, a car over 5000 km | The aura turns from green to blue, purple or red; NPC Versus never changes it |
| UP7 | Two machines | LAN versus at full speed: pause for 10 s, continue | The car slows gently to 120 km/h, and nobody shoots past |
| UP8 | Two machines | Lobby: `CHANGE CAR`, the new car tile, register one | Back in the lobby with it, NOT READY |
| UP9 | All | `DISPLAY`: `REFUSING CHALLENGERS` off; a time attack and a story race | No sign |
| UP10 | All | `VOLUME > MUSIC`: `MENU MUSIC VOLUME` OFF; a race; the music select | The menus are silent, the race and the previews are not |
| UP11 | All | A time attack of more than 10 minutes | The time is in the ranking |
| UP12 | **HW** Switch, Android; PC | Start once, put a PNG of 816 x 256 in `mods/nameplate`, start again and race | The folder was made by the game (on PC by the package); the picture is the plate at the bottom right |

### Mods, and the DLC Manager in EXTRAS (`v1.6.0`, Full and Mini)

Everything is in `EXTRAS > MODS` ([guide](features/MODS.md)). `python3 tools/modkit.py samples <folder>` makes a sample of each type and, in `bad/`, files the game must refuse. The marked ones no script can check: do MO5, MO16, MO20, MO23 to MO29 first.

Seen on Linux by script: MO1, MO2, MO8 to MO11, MO18, MO30 to MO33, and the list of MO23 and MO24 with `MT3DX_FILE_LIST=1`. A phone ran an earlier build of the framework, without this version's merge. Nothing ran on a Switch or a Mac.

| # | Platform | Step | Expected |
|---|---|---|---|
| MO1 | All | `IMPORT` each sample, each time from another tab. Rename one from `.f3mod` to `.s3mod` first | The sample's own tab opens with it chosen, and a line says what was added. Both endings work |
| MO2 | All | `IMPORT` some files of `bad/`, and a `.png` | Each is refused with its reason. Nothing new is in the lists |
| MO3 | All | `EXPORT` a livery you made, `IMPORT` that file | The file is a `.f3mod`. A second entry has `LOCKED` and the maker's name, and no `EDIT` or `EXPORT` |
| MO4 | PC, Android | `NEW PACK`, `ADD SONGS`: eight or more files at once, of different kinds, one damaged, some with Japanese names | All are listed at once, up to four bars fill together, the order stays. The damaged one is refused by name |
| MO5 | All | Listen to each song, choose the pack on `METER & BGM`, race | Every song sounds right from start to end, no click where it repeats |
| MO6 | PC, Android | Race while songs are still converted | They go on and are there when you come back |
| MO7 | All | `LOUDNESS` of one song, race, `EXPORT`, `IMPORT` | Only that song changes. The imported copy has 0 dB everywhere |
| MO8 | All | Delete the pack your car uses, race | The arcade's music plays |
| MO9 | All | A pack on the car, then NPC Versus and Local Multi | The pack plays |
| MO10 | All | `USE ON MY CAR`, look at the garage and race, then `TAKE IT OFF` | The livery is in both places, then the car's own paint is back |
| MO11 | All | `NEW LIVERY > OPEN THE EDITOR`: add a picture, drag it, its squares and the knob; `FADE`, `OTHER SIDE`, `COPY`, `UNDO`, `DONE` | The picture follows. `UNDO` takes back one drag each time |
| MO12 | All | `UV`: drag a picture from the left side to bonnet, right side, front and rear | It is on that part of the car, and `LOOK ROUND` shows it readable |
| MO13 | PC | `1. SAVE THE TEMPLATE`, paint letters on it, `2. ADD MY PICTURE` | Everything sits where you painted it, letters are not mirrored |
| MO14 | All | Wear a livery in Local Multi and with the Lab's car sizes | It is on your car in every view, at every size |
| MO15 | All | Name a livery, a plate and a pack in Japanese; export and import one | Readable everywhere. On Switch and macOS each letter shows as `?`, the name is kept |
| MO16 | **HW** Android | MO4 and MO11 on the phone; with a pad, `LB` / `RB` in a text field | The file picker takes many songs. Two fingers work the picture. Android's keyboard is up at once with the old text |
| MO17 | **HW** Android | `EXPORT` a mod | The file is in `Downloads/Fura3DXPlus` too |
| MO18 | All | `USE IT` with the sample plate, `SPEED UNIT: MPH`, race; then `ARCADE PLATE` | The parts are where the sample puts them, with `mph`. Then the game's own plate |
| MO19 | PC | Drop ten songs on the window in a pack's `EDIT`. Copy a `.f3mod` into `mods/`, open `MODS` | All ten go in. The mod is in its tab, the file in `mods/imported` |
| MO20 | **HW** Windows | MO4 with many files marked; a song and a `.f3mod` with Japanese names; a Japanese name in the menus | All come in, the names are right, the letters are drawn |
| MO21 | PC without `ffmpeg` | Add an `.mp3`, then an `.ogg` | The first is refused with a text about `ffmpeg`, the second goes in |
| MO22 | macOS | Build it; MO4 | The file window takes many files |
| MO23 | **HW** Switch | Copy a `.f3mod`, a `.s3mod`, a PNG, two `.ogg` and an `.mp3` into `mods/files/` on the SD card. `IMPORT`, by pad and by touch | The list shows the two mods only. One press adds one, BACK closes the list |
| MO24 | **HW** Switch | `ADD SONGS`: add both `.ogg` one after another, `DONE` | The `.mp3` is not in the list. The list stays open until `DONE`. Both songs play |
| MO25 | **HW** Switch | Press `NAME` with the pad, then by touch; OK, then again and cancel | The system's keyboard has the old text. OK keeps the new one, cancel does not |
| MO26 | **HW** Switch | `USE ON MY CAR`, look at the car from close and from far, in the garage list and in a race, docked and handheld | The colours are right, nothing is garbled, no shimmer far away |
| MO27 | **HW** Switch | Livery editor: ten pictures, `UV`, `DONE`, `EXPORT` | It stays smooth and does not close. The exported file imports again |
| MO28 | **HW** Switch | Four cars in Local Multi, one with a livery and a pack; then a big DLC map | No crash, 60 FPS as before |
| MO29 | **HW** two devices | LAN versus, both cars with a pack, one with a livery | Both hear the arcade's song that was chosen. Only its owner sees the livery. A time attack afterwards plays the pack again |
| MO30 | All (Full) | `EXTRAS > DLC MANAGER`, LEFT / RIGHT, BACK | Tabs `ALL`, `MAPS`, `COURSES`. BACK is in EXTRAS on the `DLC MANAGER` row. `OPTIONS` has no such row |
| MO31 | All (Full) | With an old music pack in `dlc/`: look at it, press OK, then VIEW twice | It says `NOT USED` and where music is now. OK does nothing, VIEW twice uninstalls it |
| MO32 | All | Start with a save whose car used `CUSTOM MUSIC` or a DLC music pack | The save loads, the car has the arcade's music |
| MO33 | Lite | Open EXTRAS; race with a PNG in `mods/nameplate` | Only `CAR VIEWER`. The picture is the plate |

### Menus: scrolling, highlight first, bigger rows (`v1.5.1`)

| # | Platform | Step | Expected |
|---|---|---|---|
| UX1 | **HW** Android | LOCAL MULTI's setup page | Rows are large enough to read and press; six show at a time, the rest by scrolling; `START` stays in the bottom bar |
| UX2 | **HW** Android, Switch handheld | Drag that list slowly, then flick it, then touch it while it glides | It follows the finger exactly, glides on after a flick and stops where the finger lands, also between two rows. It never jumps by a row |
| UX3 | PC | The same list with the mouse wheel, and by dragging the scroll bar | It scrolls; the selected row does not change |
| UX4 | All, pad | Game mode select: DOWN, DOWN, DOWN; then the view button | `FREE DRIVE` lights, then `OPEN ROAM`, then the discs again; the view button lights `FREE DRIVE`. Nothing opens until OK |
| UX5 | All, pad | OPEN ROAM's area select and Time Attack's course select: the view button, then OK twice, then LEFT until the cards move | `TRAFFIC` lights and does not change; each OK flips it; then the cards have the pad again |
| UX6 | All, pad | A long list: UP on the first row; then hold DOWN | It goes to the last row or `START`; the held key stops at the end |
| UX7 | Touch | Press a row or a pill, slide off it, let go | It lights while the finger is on it; nothing happens |
| UX8 | Touch | Swipe sideways on the course, area, car, garage, DLC map and mode screens, slowly and quickly | One card for each card's width, one for a quick swipe; a swipe never picks a card |
| UX9 | Touch | Local Multi with 2 humans on one screen: both swipe their car select at once | Each view follows its own finger |
| UX10 | All | LOCAL MULTI: 4P, 1 human, `CPU CARS: CHOOSE`, `VIEW MODE: SPLIT ALL`; choose your car, then the CPUs' | After your gearbox the frame of 2P gets thicker; maker, car, colour, then 3P, then 4P; no gearbox question for them. The race has those cars |
| UX11 | All | The same: BACK on 3P's maker select, then BACK three times | 2P's colour opens again, then its car, its maker, then your gearbox |
| UX12 | All | NPC VERSUS, 3 rivals, `RIVAL CARS: CHOOSE`; choose with the pad, then again by touch | Full screen with a badge `RIVAL 1` to `RIVAL 3`; the race has those cars. Tapping the area cards works too |
| UX13 | All | Finish that race: RESTART, then NEW RACE | RESTART keeps the cars; NEW RACE asks for them again |
| UX14 | All | `COURSE: CHOOSE`, the C1 area | The names of C1's four starts flick past with a tick each, slow down and stop with the select sound; the race starts there |
| UX15 | All | `COURSE: RANDOM`; then an Osaka or Nagoya race | No vote, straight to the roll; with one start the plate just shows |
| UX16 | All | `HUMAN PLAYERS: 0`, `COURSE: CHOOSE` | 1P chooses the area in the first view; left alone, the game chooses after 20 s |
| UX17 | Two machines | LAN versus, and FREE DRIVE | As before: no roll |
| UX18 | All | Give a CPU a Special Vehicle and race it, 5 km | It races to the end. Not tested so far: note how it drives |
| UX19 | All | LOCAL MULTI: press `START` (once by pad, once by touch or mouse), then BACK | The setup page opens with the first row selected; `START` is dark again, not orange. The same for NPC VERSUS, and `LAUNCH` in the Lab |
| UX20 | All | Single Player, BACK in the garage; then LOCAL MULTI, `NPC VERSUS`, BACK in the garage, BACK | The three discs with Single Player lit; then Local Multi with `NPC VERSUS` selected; then the three discs with Local Multi lit |
| UX21 | All | LOCAL MULTI, 2 humans, `COURSE: CHOOSE`: 1P votes, then BACK twice | The vote is taken back; the second BACK opens both players' colours again with the cars they had. With `CPU CARS: CHOOSE` it opens the last CPU's colour instead |
| UX22 | All | Select 10 OUTRUN, open `FREE DRIVE`, BACK; Lab with `FREE DRIVE`, `LAUNCH`, choose a car, BACK on the areas | 10 OUTRUN is still selected; the second one returns to the Lab |
| UX23 | All | Race a DLC map, pause, EXIT; the same with a DLC course; then BACK | The DLC list it was started from; BACK then goes to the areas or the courses |
| UX24 | All | Light `FREE DRIVE` with the pad and look at it; move away; hold the same button down with the mouse or a finger. The same with `TRAFFIC: ON` on OPEN ROAM's areas and `START` in NPC VERSUS | The same picture both times: rounded, orange, silver rim, white letters and arrow. No square brown box |
| UX25 | All (Full) | Look at the pause menu's `FREE CAM` and `REPLAY`, the Free Cam, `EXTRAS > MODS` with a livery's editor and its `NAME` window, the DLC Manager, the key bindings' tabs and the car viewer; by pad, then by mouse or touch | All buttons are rounded and grey, the chosen one or the open tab orange, `DELETE` and `DEL` dark red. Those that cannot be pressed now are paler. Everything is where it was |
| UX26 | All (Full) | `DLC MAPS`, then `DLC COURSES`: one card left and right; tap a card two places away; swipe over two cards; press BACK while the cards move | The cards slide and grow or shrink on the way, without a black flash. The swipe ends two cards further. BACK leaves at once |
