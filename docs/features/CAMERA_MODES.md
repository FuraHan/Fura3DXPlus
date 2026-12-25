# Custom Camera Modes, Stationary Cinematic Cam & Free Cam

**Status:** Implemented & Verified (`v1.1.0`–`v1.1.1`) — Linux, Windows, macOS, Nintendo Switch (`deko3d`), and Android (`arm64-v8a`).

---

## 1. Camera Views (`src/car.h`, `src/car.c`, `src/app.c`)

Cycling **View Change** in-race (or selecting **Options → Gameplay → `DEFAULT CAMERA`**) steps through 8 camera modes (`CAM_CYCLE_VIEW[8]`):

| Cycle Index | Enum | Display Name | Behavior |
|---|---|---|---|
| `0` | `CAR_VIEW_BEHIND` | `ARCADE CHASE` | Original rigid arcade chase camera; respects global **Camera Distance** (`NEAR (ARCADE)` is bit-for-bit untouched). |
| `1` | `CAR_VIEW_CHASE` | `DYNAMIC CHASE` | Critically-damped spring chase camera trailing velocity heading (`CHASE CAM FEEL`: `TIGHT` / `BALANCED` / `LOOSE`). |
| `2` | `CAR_VIEW_ACTION` | `ACTION CAM` | Experimental Need for Speed–style chase cam: low rear stance, acceleration/speed pullback + FOV kick, lateral cornering swing, subtle Dutch-angle horizon roll (`±4.4°`), and >200 km/h micro-rumble. |
| `3` | `CAR_VIEW_NOHESI` | `MOUNTED CAM` | Experimental GoPro / Insta360 rear-boom mounted cam: bolted rigidly to the car's trunk/chassis (`up = car_up`) with ultra-wide 360-style FOV (`1.62–1.82 rad`) and high-speed boom vibration. |
| `4` | `CAR_VIEW_DRIFT` | `DRIFT CAM` | Experimental drift camera: locks strongly (92%) to travel velocity and aims ahead toward the corner exit so your car swings wide across the frame during drifts. |
| `5` | `CAR_VIEW_DRONE` | `DRONE CAM` | Experimental FPV chase drone: true 3D world-space spring flight behind the car with gentle cinematic cornering swoop and FPV horizon banking roll (`±8°`). |
| `6` | `CAR_VIEW_HOOD` | `HOOD CAM` | Renders own car hood/brow + full arcade rearview mirror (`GetInfoCarMirror`, `own = 0`). Automatically adapts height/forward offset via `sync_hood_bounds()` (`model->batches[i].hi[1..2]`) so sports cars sit at the windshield base and tall vans like **HIACE** sit cleanly above the front roof brow. |
| `7` | `CAR_VIEW_ROOF` | `BUMPER CAM` | Original arcade bumper/roof cam with rearview mirror and `BUMPER CAMERA FOV`. |

---

## 2. Global Camera Distance (`CAMERA DISTANCE`)

- **Options → Gameplay → `CAMERA DISTANCE`** (`chasedist` in `option`) applies globally to **Arcade Chase**, **Dynamic Chase**, and **Action Cam**:
  - `0` — **`NEAR (ARCADE)`** (default; original arcade distance)
  - `1` — **`MEDIUM`**
  - `2` — **`FAR`**
  - `3` — **`HIGH`** (elevated camera for maximum traffic visibility)
- **In-race hotkey (PC):** Press **`V`** during a race (`app_cam_dist_cycle()` in [`src/app.c`](../../src/app.c), `SDLK_v` without modifiers in [`platform/sdl2/main_sdl.c`](../../platform/sdl2/main_sdl.c)) to cycle distance live with an on-screen toast.

---

## 3. Stationary Cinematic Cam (PC / Switch / Android)

- **Auto-activation:** Activates automatically after **6 seconds** of idling stopped (`< 2.5 km/h`, no throttle).
- **Manual toggle when stationary:** Press **`B`** on keyboard or **`SELECT` / `-`** on controllers (`car_cinematic_toggle()` / `app_cinematic_toggle()`).
- **Angles:** Cycles 4 HUD-free showcase angles — Low Hero Orbit, Front 3/4 Headlight Sweep, Rear 3/4 Wing/Exhaust Sweep, and High Crane Orbit — and exits immediately when you accelerate or press View Change.

---

## 4. 4P Split-Screen & Experimental Lab Compatibility

- **4P Split-Screen:** Per-sim spring state (`P.chase_*`, `P.action_*`, `P.hood_max_*`) and `CAM_CYCLE_VIEW[G.local_cam[p] % CAM_CYCLE_COUNT] != CAR_VIEW_ROOF` ensure all 4 viewports are independent and own-car meshes/shadows render in every view except Bumper Cam.
- **Experimental Lab:** Integrates with `lab_scale_cam()` (projective-similarity eye scaling vs. `FIXED (NORMAL)` RC/Giant camera mode) — see [`EXPERIMENTAL_LAB.md`](EXPERIMENTAL_LAB.md).

---

## 5. Free Cam (`v1.3.2`, Full edition only)

**Status:** Implemented. Verified on Linux (headless shots of every mode, AUTO PILOT and AUTO CPU, hidden UI, the pause pill). Switch and Android compile but are not hardware-tested.

A free camera for screenshots and videos. Open the pause menu in a race of your own and choose the **FREE CAM** pill under the discs (down from the discs, or tap it). The scene starts **frozen**: the car, traffic, timer and sound stand still while you fly. It is offered in every single-player race (time attack, story, 10-in-a-row, free drive, Open Roam, the lab), not in versus or local matches, and not in Lite. Its controls follow the port's list style ([`ui-reference/`](../../ui-reference/README.md)): dark strips, a brown chip with an orange underline for what is on.

| Mode | What it does |
|---|---|
| `DRONE` | Free flight in the world. Smoothed velocity gives a drone's inertia. Starts from the camera the race had, so there is no jump. |
| `ORBIT` | Circles the car. Look swings round it and tilts up/down, move zooms in/out and raises or lowers the aim point. |
| `FOLLOW` | A drone parented to the car: its place is kept in the car's heading frame, so it rides along while the car drives. Meant for watching AUTO. |

Switching modes keeps the camera where it is. **RESET** puts it back behind the car (and clears roll and FOV).

### The controls

| | Pad | Keyboard / mouse | Touch (Switch handheld, Android) |
|---|---|---|---|
| Move / strafe | left stick | `W A S D` | left thumb anywhere on the left half (floating stick) |
| Look | right stick | arrows, or right mouse drag | right thumb on the right half |
| Down / up | `ZL` / `ZR` | `Q` / `E` | `DOWN` / `UP` buttons |
| Zoom (FOV) | `LB` / `RB` | `+` / `-`, mouse wheel | `FOV -` / `FOV +` pills (hold) |
| Roll | D-pad left / right | `Z` / `C` | `LEVEL` pill resets it |
| Speed (`SLOW` / `NORMAL` / `FAST`) | D-pad up / down, `L3` held = fast | `Shift` held = fast | `SPEED` pill |
| Run / freeze the scene | `A` | `Space` | `SCENE` pill |
| Mode | `X` | `F` | `MODE` pill |
| Auto drive | `LB` + `RB` together | `G` | `AUTO` pill |
| Photo | `START` | `P` | shutter button (right edge, the big white ring) |
| Record a video (press again to stop) | `SELECT` | `R` | record button (right edge, above the shutter) |
| Hide UI | `Y` (again to show) | `H` (again to show) | `HIDE UI` pill. Hidden is fully clean: tap the side edge once, or tap twice anywhere, and a `SHOW UI` button appears for 3 s |
| CPU level | `ZL` + `ZR` together | | `CPU` pill (any input: cycles `EASY` … `ACE`) |
| Reset camera | `R3` | `Backspace` | `RESET` pill |
| Exit (back to the pause menu) | `B` | `Tab` | `EXIT` pill, or the phone's back key |

Hints under the scene follow the last input used (keyboard, pad or touch).

### Photos, videos, sound and NPC Versus

- **Capture** (`src/capture.c`): a photo or a video frame is read back right after the scene is drawn and before the Free Cam controls, so it never shows the UI. A white flash and a toast confirm a photo; a red `REC mm:ss` chip shows while recording.
  - Photos: `<save>/captures/photos/photo_YYYYMMDD_HHMMSS.png`. Videos: `<save>/captures/videos/video_<stamp>.mp4`. Both live under one `captures/` folder, photos and videos apart.
  - **Switch and Android also put a photo in the system gallery** (`platform_gallery_photo`, a weak hook `capture.c` calls once the PNG is written): the Switch Album (`capssu`, a 1280×720 picture: the frame fitted and averaged down, black bars for another aspect; only works while the game runs as an application, else `PHOTO SAVED (NOT IN THE GALLERY)` and the file stays in the save folder) and Android's `Pictures/Fura3DXPlus` (`MainActivity.savePhoto`, MediaStore, Android 10 and later). Hardware-untested.
  - Video is **PC only for now**. It pipes raw frames (60 fps, real time) to `ffmpeg` (H.264) when it is on the `PATH`; otherwise it writes a `video_<stamp>/frame_00001.png` folder to join later. Switch and Android show `RECORDING IS PC ONLY FOR NOW`; their photos are written to the save folder (a proper gallery path is still to do).
  - Leaving the Free Cam stops a recording.
- **Sound:** while the scene is frozen only the music plays (engines, tyres, wind and the rest are silent).
- **NPC Versus** (the Versus Battle disc, Full-CPU / 1P with NPC rivals): the pause menu offers FREE CAM during the race. The scene freezes with every car. AUTO (`PILOT` or `CPU`) drives your car against the NPC rivals. The camera can follow any of the cars (§6). Leaving it returns to that pause menu. Plain two-to-four-player splitscreen and online versus do not offer it.

### Scene and AUTO

- **SCENE: FROZEN / MOVING** (starts frozen). Moving runs the arcade's steps again.
- **AUTO** (only while moving; greyed otherwise): who drives the car.
  - `OFF`: nobody. The pad and keys fly the camera, so the car gets no input and rolls on its own (the automatic gearbox creeps).
  - `PILOT`: the arcade's own pilot (`CMcPilot`, the slow smooth driving the game uses after a time attack's goal). `car_autopilot(1)`, it holds at least 54 km/h.
  - `CPU`: the versus CPU driver (`src/ai.c`) on its own slot, at the level the `CPU` pill sets (`EASY`, `NORMAL`, `HARD`, `EXPERT`, `ACE`; `ACE` to start, kept between visits). The versus AI driver and the Free Cam share `ai_drive()` in `src/app.c`.
  - Both gas pedals are eased: the pilot's gas follows its speed shortfall at a limited rate and the CPU's gas is slew-limited, so neither snaps on and off (the exhaust and turbo sounds).
  - Both need a stock road in a race without rival cars: on a DLC map, in a story race or in a 10-in-a-row the pill reads `N/A` (the car would be left behind).
- Pilots are handed back (`car_autopilot(0)`) on exit. The Free Cam also closes by itself if the race leaves its running state (time up, goal).

### Replay

The replay is this Free Cam in a replay mode (a timeline, two more cameras): [`REPLAY_SYSTEM.md`](REPLAY_SYSTEM.md).

### Files and symbols

- `src/freecam.c`, `src/freecam.h`: all state (`F`), `freecam_begin` / `_step` / `_apply` / `_draw` / `_end`, and the input entries (`freecam_button`, `_key`, `_mouse`, `_touch`). Lite gets inline stubs in the header, and `freecam.c` is excluded from the Lite source lists in `build.py`, `platform/android/build_apk.py` and `platform/switch/Makefile`.
- `src/car.c`: `car_cam_lookat()` exports the cinematic cam's look-at builder.
- `src/menu.c` / `menu.h`: the pill (`menu_pause.free_cam`, `.pill`, `.to_cam`) and `MENU_FREECAM`.
- `src/app.c`: `freecam_enter` / `freecam_leave`, the freeze (`steps = 0` and no pose blend while frozen), the zeroed car input, the AUTO branches in the sim step, `freecam_apply` before the scene is drawn, and `freecam_draw` in place of the HUD. `app_racing()` is false while it is up, so race keys do nothing.
- `platform/sdl2/main_sdl.c`: keys (`fc_key_of`), right-drag look and the wheel become events 16, 17 and 18. Switch and Android need nothing: pad buttons arrive through `app_input`, sticks through `app_axis_p`, touches through `app_touch`, and the back key through `app_back_key`.
- `src/capture.c` / `capture.h`: PNG writer (zlib), the ffmpeg pipe, folder layout. Lite gets header stubs and the file is out of the Lite lists.
- Test hooks: `MT3DX_FREECAM`, `MT3DX_FREECAM_AUTO`, `MT3DX_FREECAM_PHOTO`, `MT3DX_FREECAM_REC` ([`TESTING.md`](../TESTING.md)); `MT3DX_FREECAM` also opens it in an NPC Versus race (`MT3DX_LOCAL_TEST=2:npc_race`).

### Limits

Not in split-screen with players, nor in online versus (the versus sim cannot freeze, and split-screen has four viewports). No depth of field, filters or screenshot button. Mouse look is PC only.

---

## 6. Spectator (`v1.5.0`, Full edition only)

**Status:** Implemented. Verified on Linux by script (every camera, changing the car, pause, restart, new race, the race's end, the touch layout's picture). Not tested on Switch and Android, nor by hand.

Watch a race of 2 to 4 CPU drivers with one full-screen camera: `LOCAL MULTI`, `HUMAN PLAYERS: 0`, `VIEW MODE: SPECTATE`. Each driver's level is set there too ([`LOCAL_MULTIPLAYER.md`](LOCAL_MULTIPLAYER.md)). It is the Free Cam of §5 with a car to choose:

| | Pad | Keyboard | Touch |
|---|---|---|---|
| Previous / next car | D-pad left / right | `[` / `]` | `CAR` pill (next) |
| Roll | hold `L3`, D-pad left / right | `Z` / `C` | none, `LEVEL` resets it |
| Pause menu | `B` | `Tab` | `PAUSE` pill |

All other controls are those of §5; `AUTO` and `CPU` are gone, nobody plays.

- It starts in `FOLLOW` behind `1P`, the scene running. `MODE` goes through five cameras: `DRONE`, `ORBIT`, `FOLLOW`, `DRIVEN` (that car's own camera, without its instruments) and `TRACKSIDE` (one by the road that the car drives past).
- A line at the bottom tells which car it is, its place, its speed (`SPEED UNIT` counts) and the way left.
- You hear the followed car only.
- The race ends when every car is in. `CONTINUE`, `RESTART`, `NEW RACE` and `EXIT` are as in any local race.
- **In an NPC Versus race** the Free Cam has the same `CAR` control and the two extra cameras. Leaving it gives you your own car back.

**How it works:** `freecam_cars(n, watch)` after `freecam_begin()` gives the Free Cam more than one car. `freecam_car()` says which one, and `src/app.c` draws and sounds only that seat. `freecam_switch()` gives the last car its own camera back. `local_watch()` in `src/app.c` is true for a watched race.

**Test hooks:** `MT3DX_LOCAL_TEST=4:watch` starts one, `MT3DX_WATCH=<car>[:<mode>]` (0 is `1P`) changes the car and the camera ([`TESTING.md`](../TESTING.md)).

**Not built:** spectators in LAN and online versus (an idea for the Big Lobby), another car in a replay (it records your own), two followed cars side by side.
