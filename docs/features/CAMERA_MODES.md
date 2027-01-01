# Cameras, Free Cam and spectator mode

**Status:** the eight cameras and the cinematic camera work (`v1.1.0`, `v1.1.1`) on Linux, Windows, macOS, Nintendo Switch and Android (`arm64-v8a`). The Free Cam (§5) and spectator mode (§6) have their own status lines. Full edition only.

## 1. The eight cameras (`src/car.h`, `src/car.c`, `src/app.c`)

**View Change** in a race goes through them (`CAM_CYCLE_VIEW[8]`). `DEFAULT CAMERA` under **Options > Gameplay** sets the one a race starts with.

| Index | Enum | Name | What it does |
|---|---|---|---|
| `0` | `CAR_VIEW_BEHIND` | `ARCADE CHASE` | The arcade's own chase camera, fixed behind the car. With the distance at `NEAR (ARCADE)` it is exactly the arcade's |
| `1` | `CAR_VIEW_CHASE` | `DYNAMIC CHASE` | Follows the way the car travels, on a damped spring. `CHASE CAM FEEL`: `TIGHT`, `BALANCED`, `LOOSE` |
| `2` | `CAR_VIEW_ACTION` | `ACTION CAM` | In the style of Need for Speed: low behind the car, pulls back and widens with speed, swings out in bends, leans up to `±4.4°`, and trembles a little over 200 km/h. Experimental |
| `3` | `CAR_VIEW_NOHESI` | `MOUNTED CAM` | An action camera on a boom behind the car, fixed to its body (`up = car_up`), with a very wide view (`1.62–1.82 rad`) and a shake at speed. Experimental |
| `4` | `CAR_VIEW_DRIFT` | `DRIFT CAM` | Follows the direction of travel (92%) and looks to the corner's exit, so the car swings across the picture in a drift. Experimental |
| `5` | `CAR_VIEW_DRONE` | `DRONE CAM` | A drone flying after the car on a spring, which swoops and banks (`±8°`) in bends. Experimental |
| `6` | `CAR_VIEW_HOOD` | `HOOD CAM` | The bonnet and the arcade's mirror (`GetInfoCarMirror`, `own = 0`). `sync_hood_bounds()` measures the car (`model->batches[i].hi[1..2]`): at the windscreen in a sports car, above the front of the roof in a tall van like the HIACE |
| `7` | `CAR_VIEW_ROOF` | `BUMPER CAM` | The arcade's bumper / roof view with the mirror. `BUMPER CAMERA FOV` sets its width |

## 2. Camera distance (`CAMERA DISTANCE`)

- **The option** (**Options > Gameplay**, saved as `chasedist` in `option`) is for Arcade Chase, Dynamic Chase and Action Cam: `0` `NEAR (ARCADE)` (the default), `1` `MEDIUM`, `2` `FAR`, `3` `HIGH` (from higher up, to see the traffic).
- **In a race on PC**, `V` changes it and a message shows the new one (`app_cam_dist_cycle()` in [`src/app.c`](../../src/app.c); `SDLK_v` without modifiers in [`platform/sdl2/main_sdl.c`](../../platform/sdl2/main_sdl.c)). Since `v1.3.2` this sets it for the camera in use only; the option is the default for the others.

## 3. SHOWCASE, the camera of a standing car

**Status:** new in `v1.6.2`. Seen on Linux by script (standing, driving, split screen, a DLC map, a replay, 4:3). Builds for Switch and Android, not tested there. Full edition only.

- It starts by itself after 6 seconds at a standstill (under `2.5 km/h`, no throttle).
- `B` on the keyboard, or `SELECT` / `-` on a controller, turns it on and off while the car stands (`car_cinematic_toggle()`, `app_cinematic_toggle()`). It ends as soon as you accelerate or press View Change.
- Eight slow shots, 7 to 10 seconds each: wide from far, a glide along the side, rising from the front lights, a slow push at the rear, a wheel, over the roof, a long lens from far away, a slow half turn. The first is always the wide one; the order changes.
- A soft fade between two shots, and black bars at the top and bottom. The race's display is hidden.
- The car's name and power show for the first seconds. Off: `SHOWCASE CAR NAME` in `OPTIONS > GAMEPLAY`, or `CAR NAME` in the Free Cam's SETTINGS while this camera is on.
- A shot with a wall or a fence in the way is left out.
- In split screen each player's part has its own.
- The same camera is in the Free Cam (§5), there also for a moving car.

**Code:** the shots are in `src/showcase.h` (one table for both uses), the idle camera in `apply_custom_cameras()` (`src/car.c`), the fade, bars and name in `showcase_draw()` (`src/app.c`).

## 4. Split-screen and the Lab

- **Split-screen:** each seat has its own springs (`P.chase_*`, `P.action_*`, `P.hood_max_*`). A seat's own car and shadow are drawn in every view but Bumper Cam (`CAM_CYCLE_VIEW[G.local_cam[p] % CAM_CYCLE_COUNT] != CAR_VIEW_ROOF`).
- **Experimental Lab:** `lab_scale_cam()` moves the camera with the car's size, unless the Lab's `CAMERA SCALE` is `FIXED (NORMAL)` ([`EXPERIMENTAL_LAB.md`](EXPERIMENTAL_LAB.md)).

## 5. Free Cam (`v1.3.2`, new in `v1.6.2`, Full edition only)

**Status:** the screen and the cameras below are new in `v1.6.2`. Checked on Linux by script (every camera, taps, pad, keyboard, replay, spectator, NPC Versus) and by `test/freecam_test.c`. Builds for Switch and Android, not tested there.

A free camera for screenshots and videos. Open the pause menu in a race of your own and choose `FREE CAM` under the discs. The scene starts frozen: the car, traffic, timer and sound stand still while you fly. It is offered in every single-player race and in NPC Versus, not in versus or local matches with players, and not in Lite.

### The cameras

| Group | Camera | What it does |
|---|---|---|
| `FLY` | `FREE` | A plain camera that goes where you point it. Starts from the picture the race had |
| | `DRONE` | Has weight: it leans, picks up speed, drifts on when you let go and stops by itself. Flying sideways, the picture leans a little and the nose turns up to 8 degrees that way, then comes back |
| | `FPV` | A racing drone: always going forward, leans hard into bends, very wide picture. Let go and it levels itself |
| `CAR` | `ORBIT` | Circles the car |
| | `FOLLOW` | Rides along with the car at the place you put it |
| | `MOUNT` | Fixed to the car, so it leans with it: `FRONT`, `FRONT WHEEL`, `REAR WHEEL`, `SIDE`, `ROOF`, `REAR` |
| | `CHASE CAR` | A camera car nobody sees, with an `ACE` at the wheel, that keeps pace with yours: `LEFT`, `AHEAD`, `RIGHT`, `BEHIND` (its `SIDE` button) |
| | `HELICOPTER` | High and far with a long lens, follows late. Stays up over tunnels and bridges (`COLLISION`, below) |
| `PLACE` | `TRIPOD` | Stands where you put it and turns with the car. `TO THE CAR` puts it by the road ahead of the car |
| | `TRACKSIDE` | Stands by the road; the car drives past, then it stands further on. A place lasts 6 to 8 seconds at any speed |
| | `PATH` | Goes through up to 16 places you choose, in a smooth curve |
| `AUTO` | `DRIVEN` | The car's own camera |
| | `DIRECTOR` | Changes the camera every 4 to 8 seconds, never to the same one twice running. In a replay the same moment always has the same shot |
| | `SHOWCASE` | Slow shots that show off the car, standing or driving (§3). In a replay the same moment always has the same shot |

Changing the camera starts from the picture as it is where that makes sense. `RESET` puts the camera back at its own first place.

**A path:** choose `PATH`, move, `ADD POINT`, move on, `ADD POINT` again. In a scene, `PLAY PATH` in SETTINGS runs it in 5, 10, 20 or 30 seconds. In a replay each point belongs to its moment and has a mark on the timeline: pause, move, add, go on to another moment; when it plays, the camera follows the path. A path is gone when you leave the Free Cam.

**The camera car (`CHASE CAR`):**

- It is driven by the CPU driver's own code (`ai_step()`, level `ACE`) with a simple car, and takes bends, islands and traffic by itself. Its speed holds the gap to your car.
- It touches nothing and nobody sees it: your race is not changed.
- `AHEAD` and `BEHIND` always hold their place. `LEFT` and `RIGHT` come closer, go wider or drop back behind your car where a wall or traffic is in the way, or when your car moves over to them, and then return. In a fast, narrow race they are behind your car for a third to a half of the time.
- In a replay and on DLC maps and courses it cannot drive (their road data does not fit). There the camera follows your car's own way, a little ahead or behind.

**Solid walls:** `FREE`, `DRONE` and `FPV` slide along the road, walls, buildings and cars instead of going through them. `ORBIT`, `FOLLOW`, `CHASE CAR` and `SHOWCASE` come closer to the car when something is in between, and go back out. `TRIPOD` cannot be put inside a wall. A `PATH` goes where you put it.

**Tail light trails:** the red streaks behind the rivals' lamps are on the cars from every side (`v1.8.0`; before, they stayed on the screen where the car would be in the race's own view). They are made for the race's camera, so only cars whose lamps it sees have them. A replay has none, and neither has SHOWCASE while you stand still (§3).

**`COLLISION`** in SETTINGS switches this off or on for the camera you are using; each camera remembers its own. It is `ON` for all but `HELICOPTER`. With it `ON`, the helicopter jumps down behind the car when a roof, deck or bridge hides the car, and rises again when the sky is free: in a city with roads over roads that happens often. With it `OFF` it never jumps, but does not see the car in a tunnel. In `DIRECTOR` the helicopter's shots always come down, since `DIRECTOR` has to show the car.

### The screen

- **Top:** `EXIT`, the four groups, `SETTINGS`, `HIDE UI`. The lit group shows its camera's name. Tap a group and its cameras open under it; choose one and the row closes.
- **Left:** `SCENE`, `AUTO DRIVE`, `MOVE SPEED`, and the camera's own button (`PLACE`, `SIDE`, `TO THE CAR`, `ADD POINT`). In a replay `REPLAY`, `REPLAY SPEED`, `START`. In a race of several cars `CAR` first, and `MOVE SPEED` is in SETTINGS.
- **Bottom:** zoom (`1.0X` is the race's own picture), `LEVEL`, `RESET`. A replay's timeline is above them.
- **Right:** record and the shutter.
- **SETTINGS:** `COLLISION`, `DRONE STICKS`, `INVERT STICK`, `HANDHELD` (`OFF`, `LIGHT`, `STRONG`: a hand's sway, over any camera), `CPU LEVEL`, `CAR NAME` (with `SHOWCASE`), the path's rows and what a pad cannot reach on the screen. In a race of several cars also `AUTO FOCUS` (§6). `COLLISION`, the two stick rows, `HANDHELD`, `CAR NAME` and `AUTO FOCUS` are saved.
- Messages (`POINT 1 OF THE PATH`) take the help line's place.
- The keys are on the buttons, for the keyboard or pad you used last. A line of help shows for 5 seconds when the camera or the input changes.

### The controls

| | Pad | Keyboard / mouse | Touch (Switch handheld, Android) |
|---|---|---|---|
| Choose a camera | `X` opens the row; D-pad left / right goes through all, up / down by group; `A` takes it, `B` or `X` closes | `F` next camera, `Shift` + `F` next group | a group, then the camera |
| Move | left stick | `W A S D` | the four arrows; with `DRONE`, `FPV`, `ORBIT` and `FOLLOW` a stick under the left thumb |
| Look | right stick | arrows, or right mouse drag | drag anywhere; with a stick camera the right thumb's stick |
| Down / up | `ZL` / `ZR` | `Q` / `E` | `DOWN` / `UP` |
| Zoom | `LB` out, `RB` in | `-` out, `+` in, mouse wheel | `-` / `+` (hold) |
| Tilt | D-pad left / right | `Z` / `C` | `< TILT` / `TILT >` (hold), `LEVEL` |
| Speed | D-pad up / down, `L3` held = fast | `Shift` held = fast | `MOVE SPEED` |
| Run / freeze the scene | `A` | `Space` | `SCENE` |
| The camera's own button | `ZL` + `ZR` together | `K` | the last button on the left |
| SETTINGS | `LB` + `RB` together, then D-pad and `A`; `B` closes | `O`, then arrows and `Enter` | `SETTINGS`; tap a value's left or right half |
| Auto drive | in SETTINGS | `G` | `AUTO DRIVE` |
| Photo / video | `START` / `SELECT` | `P` / `R` | the white / the red button |
| Hide UI | `Y` (again to show) | `H` (again to show) | `HIDE UI`. Then tap the side edge once, or anywhere twice, and `SHOW UI` appears for 3 s |
| Reset the camera | `R3` | `Backspace` | `RESET` |
| Exit (back to the pause menu) | `B` | `Tab` | `EXIT`, or the phone's back key |

The buttons on the screen have the names of the controller in use: on Switch `L`, `R`, `+`, `-` (since `v1.7.3`), elsewhere an Xbox pad's. One Joy-Con held sideways can change cameras, cars and the scene, but not fly: it has only one stick, which does the D-pad's work.

**`DRONE STICKS`:** `GAME` is as the other cameras: left stick flies, right stick turns. `REAL` is a drone pilot's: the left stick climbs and turns, the right one flies; `ZL` / `ZR` tilt the camera. With `FPV`, `REAL` turns up and down round: push the stick forward and the nose goes down.

**`INVERT STICK`** (`OFF`, `UP/DOWN`, `LEFT/RIGHT`, `BOTH`) turns the looking stick round for `DRONE` and `FPV`, on a pad and on the touch stick. Not the mouse.

### Photos, videos, sound and NPC Versus

- **Capture** (`src/capture.c`): a photo or a video frame is read back right after the scene is drawn and before the Free Cam controls, so it never shows the UI. A white flash and a toast confirm a photo; `REC mm:ss` shows over the red button while recording.
  - Photos: `<save>/captures/photos/photo_YYYYMMDD_HHMMSS.png`. Videos: `<save>/captures/videos/video_<stamp>.mp4`. Both live under one `captures/` folder, photos and videos apart.
  - **Switch and Android also put a photo in the system gallery** (`platform_gallery_photo`, a weak hook `capture.c` calls once the PNG is written): the Switch Album (`capssu`, a 1280×720 picture: the frame fitted and averaged down, black bars for another aspect; only works while the game runs as an application, else `PHOTO SAVED (NOT IN THE GALLERY)` and the file stays in the save folder) and Android's `Pictures/Fura3DXPlus` (`MainActivity.savePhoto`, MediaStore, Android 10 and later). Not tested on a device.
  - Video is PC only for now. It pipes raw frames (60 fps, real time) to `ffmpeg` (H.264) when it is on the `PATH`; otherwise it writes a `video_<stamp>/frame_00001.png` folder to join later. Switch and Android show `RECORDING IS PC ONLY FOR NOW`.
  - Leaving the Free Cam stops a recording.
- **Sound:** while the scene is frozen only the music plays (engines, tyres, wind and the rest are silent). While it runs, the followed car is heard from where it is round the camera: at its full level up to 10 m, then quieter, a quarter of it at the least.
- **NPC Versus:** the pause menu offers `FREE CAM` during the race. The scene freezes with every car. AUTO (`PILOT` or `CPU`) drives your car against the NPC rivals. The camera can follow any of the cars (§6). Leaving it returns to that pause menu. Plain two-to-four-player splitscreen and online versus do not offer it.

### Scene and AUTO

- **SCENE: FROZEN / MOVING** (starts frozen). Moving runs the arcade's steps again.
- **AUTO** (`AUTO DRIVE`; switching it on lets the scene run): who drives the car.
  - `OFF`: nobody. The pad and keys fly the camera, so the car gets no input and rolls on its own (the automatic gearbox creeps).
  - `PILOT`: the arcade's own pilot (`CMcPilot`, the slow smooth driving the game uses after a time attack's goal). `car_autopilot(1)`, it holds at least 54 km/h.
  - `CPU`: the versus CPU driver (`src/ai.c`) on its own slot, at the level `CPU LEVEL` in SETTINGS sets (`EASY`, `NORMAL`, `HARD`, `EXPERT`, `ACE`; `ACE` to start, kept between visits). The versus AI driver and the Free Cam share `ai_drive()` in `src/app.c`.
  - Both gas pedals are eased: the pilot's gas follows its speed shortfall at a limited rate and the CPU's gas is slew-limited, so neither snaps on and off (the exhaust and turbo sounds).
  - Both need a stock road in a race without rival cars: on a DLC map, in a story race or in a 10-in-a-row `AUTO DRIVE` is not offered (the car would be left behind).
- Pilots are handed back (`car_autopilot(0)`) on exit. The Free Cam also closes by itself if the race leaves its running state (time up, goal).

### Replay

The replay is this Free Cam in a replay mode (with a timeline): [`REPLAY_SYSTEM.md`](REPLAY_SYSTEM.md).

### Files and symbols

- `src/freecam.c`, `src/freecam.h`: all state (`F`), `freecam_begin` / `_step` / `_apply` / `_draw` / `_end`, and the input entries (`freecam_button`, `_key`, `_mouse`, `_touch`). The numbers to tune (the drones' weight, distances, sway) are together at the top. `CAM[]` lists the cameras; `layout()` places every button once, for drawing and for touch. A new camera: a line in `CAM[]` and `ORDER[]`, its start in `place()`, its controls in `freecam_step()`, its picture in `freecam_apply()`. `freecam_prefs()` is for the saved settings (line `freecam` in `option`: sticks, handheld, invert, car name, collision as a bit for each camera that goes through; older, shorter lines load). Lite gets inline stubs in the header, and `freecam.c` is excluded from the Lite source lists in `build.py`, `platform/android/build_apk.py` and `platform/switch/Makefile`.
- `src/camhit.c`, `camhit.h`: what the cameras cannot pass through. It reads the map's triangles near the camera from the map's file, a few pieces each frame (about 3 MB in memory), and gives a ball that slides (`camhit_slide`), a line (`camhit_ray`) and a view that fences block too (`camhit_view`). Traffic and racers are boxes. Until a piece is read, the camera is free there.
- `src/ai.c`: the camera car, `ai_pace_step()`, on `ai_ghost_step()` (a driver without a car, which `test/ai_path_test.c` uses too). `PACE_*` and `WIDE[]` are the numbers to tune. `src/app.c`: `pace_step()` gives it the road and the traffic after the car's own step.
- Cameras that follow a car run on that car's clock (its steps and the blend; a replay's time), not on the screen's: else the car shakes in a long lens.
- `src/car.c`: `car_cam_lookat()` exports the cinematic cam's look-at builder.
- `src/menu.c` / `menu.h`: the pill (`menu_pause.free_cam`, `.pill`, `.to_cam`) and `MENU_FREECAM`.
- `src/app.c`: `freecam_enter` / `freecam_leave`, the freeze (`steps = 0` and no pose blend while frozen), the zeroed car input, the AUTO branches in the sim step, `freecam_apply` before the scene is drawn, and `freecam_draw` in place of the HUD. `app_racing()` is false while it is up, so race keys do nothing.
- `platform/sdl2/main_sdl.c`: keys (`fc_key_of`), right-drag look and the wheel become events 16, 17 and 18. Switch and Android need nothing: pad buttons arrive through `app_input`, sticks through `app_axis_p`, touches through `app_touch`, and the back key through `app_back_key`.
- `src/capture.c` / `capture.h`: PNG writer (zlib), the ffmpeg pipe, folder layout. Lite gets header stubs and the file is out of the Lite lists.
- Test hooks: `MT3DX_FREECAM`, `MT3DX_FREECAM_AUTO`, `MT3DX_FREECAM_PHOTO`, `MT3DX_FREECAM_REC` ([`TESTING.md`](../TESTING.md)); `MT3DX_FREECAM` also opens it in an NPC Versus race (`MT3DX_LOCAL_TEST=2:npc_race`).

### Limits

Not in split-screen with players, nor in online versus (the versus sim cannot freeze, and split-screen has four viewports). No depth of field or filters. Mouse look is PC only. The map's pictures have no thin invisible barriers, so a flying camera can still leave the road where the picture has a hole. `DIRECTOR` changes the camera, not the car.

## 6. Spectator (`v1.5.0`, Full edition only)

**Status:** works, checked on Linux by script (every camera, changing the car, pause, restart, new race, the race's end, the touch layout's picture). Watched races ran on Linux, a phone and a Switch in the test version of `v1.7.3`; not every camera was tried by hand there.

Watch a race of 2 to 12 CPU drivers with one full-screen camera: `LOCAL MULTI`, `HUMAN PLAYERS: 0`, `VIEW MODE: SPECTATE`. Each driver's level is set there too ([`LOCAL_MULTIPLAYER.md`](LOCAL_MULTIPLAYER.md)). It is the Free Cam of §5 with a car to choose:

| | Pad | Keyboard | Touch |
|---|---|---|---|
| Previous / next car | D-pad left / right | `[` / `]` | `CAR` (next) |
| Roll | hold `L3`, D-pad left / right | `Z` / `C` | `< TILT` / `TILT >` |
| Pause menu | `B` | `Tab` | `PAUSE` |
| Race HUD / cameras (`v1.7.3`) | D-pad up or down | `G` | `RACE HUD` / `CAMERAS` |

All other controls are those of §5; `AUTO DRIVE` and `CPU LEVEL` are gone, nobody plays.

- **`RACE HUD`** (`v1.7.3`) shows the followed car as its driver sees it: the car's own camera and the arcade's HUD with its dials, map, place and rivals. One row at the bottom has `PAUSE`, the car with `<` and `>`, and `CAMERAS`, which brings the free camera and its buttons back. The game remembers which of the two you used last. When the followed car finishes, its place is shown on black, as in split screen; choose another car to watch the rest.
- `MOVE SPEED` is in SETTINGS here, as in NPC Versus.
- `LEFT` and `RIGHT` of `CHASE CAR` see the other racers as traffic.
- It starts in `FOLLOW` behind `1P`, the scene running, and has all cameras of §5. `DIRECTOR` changes the camera, not the car.
- **`AUTO FOCUS`** in SETTINGS changes the car by itself, here and in NPC Versus:
  - `OFF`: you choose.
  - `FIRST` / `LAST`: the first or last car that is still racing. It stays at least 3 s on a car.
  - `SEQUENCE`: the next car every 10 s. `RANDOM`: another car every 10 s, never the same twice in a row.
  - It waits while the scene is frozen or the race is paused. Changing the car yourself switches `FIRST` and `LAST` off; with the other two the 10 s start again.
- A line at the bottom tells which car it is, its place, its speed (`SPEED UNIT` counts) and the way left.
- You hear the followed car only.
- The race ends when every car is in. `CONTINUE`, `RESTART`, `NEW RACE` and `EXIT` are as in any local race.
- **In an NPC Versus race** the Free Cam has the same `CAR` control. Leaving it gives you your own car back.

**How it works:** `freecam_cars(n, watch)` after `freecam_begin()` gives the Free Cam more than one car. `freecam_car()` says which one, and `src/app.c` draws only that seat; the sound is that car's and its neighbours' ([`LOCAL_MULTIPLAYER.md`](LOCAL_MULTIPLAYER.md) §5). `freecam_switch()` gives the last car its own camera back. `freecam_focus()` runs `AUTO FOCUS`; the choice itself is `big_focus()` in `src/biglobby.h`. `local_watch()` in `src/app.c` is true for a watched race. With `freecam_hud()` the race draws its HUD on the followed car, and `freecam_draw()` only the row of buttons.

**Test hooks:** `MT3DX_LOCAL_TEST=4:watch` starts one, `MT3DX_WATCH=<car>[:<mode>]` (0 is `1P`) changes the car and the camera ([`TESTING.md`](../TESTING.md)).

**Not built:** spectators in LAN and online versus (an idea for the Big Lobby), another car in a replay (it records your own), two followed cars side by side.
