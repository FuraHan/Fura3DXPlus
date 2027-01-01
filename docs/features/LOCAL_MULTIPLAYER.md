# Local split-screen (2 to 4 players)

How 2, 3 or 4 players race on one screen, each with the full arcade HUD, on PC, Switch and Android, and how to bring it to another Super3DX+ fork. Full edition only.

## 1. How it works

In the arcade each seat is its own cabinet: it runs its own i386 `CMachine` physics and sends a `CAR_LINK_PACKET` (`0x278` bytes) to the others over the cabinet link (`CLinx`). Split-screen keeps that. One process runs 2 to 4 separate copies of the recompiled physics, and an in-memory link hands the packets from one to the next without delay:

```
┌──────────────────────────────────────────────────────────────────────┐
│                        Single Frame (60 Hz)                          │
├──────────────────────────────────────────────────────────────────────┤
│ 1. Physics Loop (clamped fractional accumulator, drift-free)         │
│    For each seat p = 0 .. local_n - 1:                               │
│      car_sim_select(p)                                               │
│      • Deliver same-frame packets from all other seats q != p        │
│        via car_link_deliver(q, pkt[q], CAR_LINK_PACKET)              │
│      • Read human input (app_input_p/app_axis_p) OR run ai_step()    │
│      • car_update(&G.local_car[p], &in)                              │
│      • junction_step_slot(p, &G.local_car[p].race, active)           │
│      • Capture outgoing SLxPacket for next-frame loopback            │
│                                                                      │
│ 2. Render Pass (per-viewport glViewport + glScissor)                 │
│    For each visible seat p:                                          │
│      hud_set_slot(p)        -> per-seat GPU tachometer/meter cache   │
│      render_frame(...)      -> 3D world + rivals + traffic           │
│      hud_draw(...)          -> full native arcade Versus HUD         │
│      junction_draw_slot(p)  -> route choice orange/blue boards       │
└──────────────────────────────────────────────────────────────────────┘
```

### What was added to the engine

| Part | Files | What it does |
|---|---|---|
| Physics for several cars | [`src/car.h`](../../src/car.h), [`src/car.c`](../../src/car.c) | `car_sim_select(0..3)` switches between 4 independent `SIM_SLOTS[]` (the `rc_mem` and `P` state). `car_multi_sim()` is true in split-screen (`SIM_SLOTS[1].inited != 0`) |
| Dials for 4 cars | [`src/hud.h`](../../src/hud.h), [`src/hud.c`](../../src/hud.c) | `hud_set_slot(0..3)` keeps each car's rev counter, speedometer and boost gauge loaded, so 4 different cars show without reading the disk again |
| HUD in a narrow view | [`src/hud.c`](../../src/hud.c) | `hud_wide_layout()` takes a negative `edge` for a view narrower than 4:3, such as 2P (`640×720`). It shrinks everything alike: the dials stay round and nothing leaves the corners |
| Route boards for each seat | [`src/app.c`](../../src/app.c), [`src/hud.c`](../../src/hud.c) | `junction_step_slot(p, ...)` and `junction_draw_slot(p, ...)` keep a seat's route choice apart from the others' |
| Input and rumble for each seat | [`src/app.h`](../../src/app.h), [`src/app.c`](../../src/app.c) | `app_input_p(p, ...)`, `app_axis_p(p, ...)`, `app_rumble_p(p, &lo, &hi)`, `app_set_pad_info(slot, name)`, `app_local_active()` |
| Platform flags | [`src/app.h`](../../src/app.h), [`src/menu.h`](../../src/menu.h) | `app_pad_only(on)`, `app_pad_pair_row(on)`, `app_pad_pair_req(&min, &max)` |

## 2. Layouts and views

Sizes are for a 1280×720 screen.

| Mode | Views | Notes |
|---|---|---|
| 2P | left and right (`640×720` each) | The narrow HUD (negative `edge`) |
| 3P | top left and top right (`640×360`), bottom (`1280×360`) | `3P` has the whole bottom half |
| 4P | 2×2 (`640×360` each) | `1P` top left, `2P` top right, `3P` bottom left, `4P` bottom right |
| `SCREEN LAYOUT: TABLETOP` | `2P`: turned `±90°`, face to face. `3P` / `4P`: bottom row `0°`, top row `180°` | Turned views are drawn off screen first (`SIDES.prog`, no new shader). Touch controls fit each seat's view, with `TOUCH GAS: AUTO` and a shared `\|\|` pause button in the middle: [`ANDROID.md`](../platforms/ANDROID.md) |
| `VIEW MODE: AUTO (1P FULL)` | `1P` on the full screen when `local_humans <= 1` | One player against 1 to 3 CPUs. The car selects of the CPUs are full screen too, with a badge (`2P CPU`). `SPLIT ALL` shows every seat |
| `VIEW MODE: SPECTATE` (`v1.5.0`; takes the place of `AUTO` with `0` humans) | Free Cam on the full screen | Watch the CPUs race with one camera and choose the car it follows: [`CAMERA_MODES.md`](CAMERA_MODES.md) §6. The screens before the race are one full screen, as always with `0` humans |

**Fewer pixels for a slow GPU (`v1.7.3`):** `RESOLUTION SCALE` (`GRAPHICS`) and `DYNAMIC RESOLUTION` (`DISPLAY`) work in Local Multi and NPC Versus too, in every view. Only the 3D gets smaller, the HUD keeps the screen's sharpness. A Switch has neither row (`render_hq` is off there, `main_switch.c`).

- `DYNAMIC RESOLUTION` goes down a step after 60 frames with more than 3 late ones, to 58 % of the width and height at the lowest (from 20 FPS that takes about 10 seconds). It goes up again after 1200 frames without a late one. One view, two, three and four views each remember their own step until the game is closed. It is off on Mali GPUs, as in a race of one's own.
- How: `local_draw_view()` draws a view's 3D into a corner of an off-screen target (`LOCAL_VP[4..7]`), `render_stretch()` puts it on the screen, then the HUD follows. The target keeps its full size, so a new step allocates nothing. At 100 % the views are drawn straight to the screen, as before. The steps are `gov_frame()` and `gov_for()` in `src/app.c`.
- `render_stretch()` has its own shader. Android and Switch draw it only because its text is in `tools/vkprogs/` (`60f4947e8df7b348.txt`): change the shader and the file must change with it.
- Checked on Linux by script, with OpenGL and with the phone's Vulkan layer: 2, 3 and 4 views, `TABLETOP` and NPC Versus with fewer pixels, and the steps down with `MT3DX_GOV_SLOW`. The first build on a phone showed black and frozen views, because the shader's file was missing. The build with the file passed the test version's runs on a phone and a Switch.
- Where `render_hq` is off there is no step to go to, and `gov_frame()` has to stop looking for one: before 2026-12-30 every split-screen race on Switch froze about a second after its start. Test on a PC: `WMMT_NO_HQ=1 MT3DX_GOV_SLOW=99` with `MT3DX_LOCAL_TEST=4:cpu_split`.

## 3. From the menu to the finish

1. **Play mode (`SELMENU_PLAY_TYPE`):** after the title, choose `Single Player`, `Local Multi` or `Experimental Lab`. The discs are baked into `menu_extra.bin` ([`UI_REFERENCE.md`](../dev/UI_REFERENCE.md)).
2. **Setup (`MENU_LOCAL_SETUP`):** an option list (`draw_optlist()`, `orow`), for pad, touch and mouse alike. One person against CPUs with a garage car is NPC Versus, in `Single Player > Versus battle` ([`AI_NPC.md`](AI_NPC.md) §5).
   - `CARS`: 2 to 12 (Lite: `PLAYERS`, `2P` to `4P`). More than 4: [`BIG_LOBBY.md`](BIG_LOBBY.md)
   - `HUMAN PLAYERS`: 0 to 4, not more than the cars. CPUs take the other seats; with `0` you watch
   - `1P CPU LEVEL` to `4P CPU LEVEL` (`v1.5.0`), one row for each CPU seat: `EASY`, `NORMAL`, `HARD`, `EXPERT`, `ACE`, `RANDOM` (one of the five, shown nowhere; drawn again for `NEW RACE`, kept for `RESTART`)
   - `1P CONTROLLER` to `4P CONTROLLER`, one row for each human seat: what it drives with. On a PC 1P's is a choice: `KB + PAD`, `KB ONLY`, `PAD ONLY`
   - `COURSE`: `CHOOSE` (the area cards, step 4) or `RANDOM`
   - `CPU CARS`: `RANDOM`, or `CHOOSE` to pick each CPU's car yourself (step 3)
   - `TEAMS`, `TEAM WIN`, `PLAYERS`, `START ORDER`, `CAR PARTS`: [`TEAM_BATTLE.md`](TEAM_BATTLE.md) §1
   - `VERSUS BOOST`: `OFF`, or `ARCADE` for the arcade's own help for the car behind, humans included (CPUs: [`AI_NPC.md`](AI_NPC.md) §3.6)
   - `VIEW MODE`: `SPLIT ALL` / `AUTO (1P FULL)`; with `0` humans `SPLIT ALL` / `SPECTATE`
   - `DISTANCE`: `3 km`, `5 km`, `10 km`, `15 km`, `30 km`, `50 km`
   - `TIME`: `MORNING`, `NIGHT`, `RANDOM`
   - `PAIR CONTROLLERS` (where the frontend calls `app_pad_pair_row(1)`, as Switch does): opens the console's own controller screen (`hidLaShowControllerSupport`)
   - `START` is a pill in the bottom bar. UP from the first row reaches it
3. **Car and gearbox:** every human seat chooses in its own view, with its own `menu_state` (`G.local_menu[0..3]`).
   - **`CPU CARS: RANDOM`:** `ai_pick_car()` gives the CPUs standard cars, none of them twice.
   - **`CPU CARS: CHOOSE`:** once 1P's own car is done, 1P chooses maker, car and colour for one CPU after another. The view it works in has a thicker frame, the CPUs still to come are dark. With `0` humans it is one full screen, whatever `VIEW MODE` says (`local_menu_full()`). On touch, tap in that view. BACK on a CPU's maker select opens the car chosen before it. The CPU's level still sets its tune. Special Vehicles can be chosen too; how well the CPUs drive them is not tested. `RESTART` keeps the cars, `NEW RACE` asks again.
   - Code: `local_seats_open()`, `local_pick_seat()` (whose menu 1P works), `local_seat_back()` in `src/app.c`.
4. **Course (`MENU_VS_AREA`):**
   - **`COURSE: CHOOSE`:** humans vote for an area or `Omakase` (random), and CPUs vote `Omakase`. With no human player 1P chooses in the first view; after 20 s the game chooses.
   - **BACK:** takes your vote back while the others still vote. 1P's BACK without a vote opens the cars again, with the choices kept (`local_cars_again()`).
   - **`COURSE: RANDOM`:** no vote.
   - **The start roll:** the start is drawn when the area is decided. The names of the area's starts then flick past on the arcade's own plate, slow down and stop on it (about 3 s). Osaka and Nagoya have one start, so nothing rolls. The arcade draws the start unseen; the roll is this port's (`menu_local_roll()`, `draw_roll()`). LAN and online versus have none.
5. **Tuning (`MENU_SETTING`):** every car has at least 680 HP (`pw >= 14`), like the arcade's full tune. In a race of CPUs the screen shows all 4 cars turning for 3 seconds, with their HP, their `DG..HG` badge and the Power / Handling bars. `OK` or a tap skips it.
   - **Loading:** the course's page, then the cars coming in with name, car and HP, on one full screen for all players (more than 4 cars: a list). OK, `START` or a tap skips it. The course and the cars load meanwhile: [`BIG_LOBBY.md`](BIG_LOBBY.md) §2. `RESTART` goes straight to the race.
6. **Race:**
   - **Sounds:** the arcade's `3 - 2 - 1 - GO`, `TIME EXTEND` and route signs. The 1 km warning (`approach4`) plays from one seat at a time, because several at once distort.
   - **Last stretch:** every seat from `1st` to `4th` gets its message (`Keep going!` / `Don't get caught!`) and the big count of metres left.
   - **Pause:** any human can pause. `1P` always can, with `START` (`+`) or `P` on the keyboard, even when `local_humans == 0`; without humans a tap does it too, and on Android the phone's BACK. The box says who paused (`1P PAUSED`, `2P PAUSED`) and offers `CONTINUE`, `RESTART`, `NEW RACE` and `EXIT`.
   - **Finish:** the HUD goes, each seat shows its place (`1ST/4`, `2ND/4`), then the result page has everybody ([`RACE_SCREENS.md`](RACE_SCREENS.md)), and then you choose `NEW RACE`, `RESTART` or `EXIT`. `NEW RACE` lets everyone choose another car and course without going back to the main menu.

## 4. What each platform does

`src/` stays the same everywhere. A frontend says what it has through the flags in `src/app.h`:

1. **PC (`platform/sdl2/main_sdl.c`):** keyboard and several SDL gamepads (`KB + PAD`, `KB ONLY`, `PAD ONLY`). `app_p1_input_mode()` decides which player gets pad slot `0..3`.
2. **Switch and other handhelds (`platform/switch/main_switch.c`):**
   - It calls `app_pad_only(1)` after `app_init()`. `P1` then uses pad 1, the `1P CONTROLLER` row only names the pad, and controller slots `0..3` (`Handheld` / `No1` to `No4`) are `1P..4P`.
   - It calls `app_pad_pair_row(1)` and asks `app_pad_pair_req(&min, &max)` on the main thread, then opens `hidLaShowControllerSupport()`. Sound and rumble stop meanwhile. Afterwards it opens the SDL pads and the rumble again and sets the frame clock (`last = now_s()`).
   - It passes the controllers' names on (`HANDHELD`, `PRO CONTROLLER`, `DUAL JOY-CON`, `JOY-CON (L/R)`) with `app_set_pad_info(slot, name)`.
3. **A controller that goes** (switched off, its battery, its cable) is let go of by the frontend (every button, every axis), then named `""`. `app_set_pad_info()` pauses the race for that: a local race that somebody plays, or a race of your own if a controller was used last. LAN and online races go on.

## 5. Five fixes a handheld needs

The first four were checked on a real Switch. Take all five along if you port split-screen to a console.

1. **Keep the network and camera loggers out (`src/car.c`).** Upstream's delay compensation (`lx_override`, `rx_*`, `vs_contact_log`) and the camera log (`MT3DX_BBTEST`, `blackbox`) keep one car's state. With four in `SIM_SLOTS[0..3]` they mix the cars up and write to the SD card all the time, and the race slows down and speeds up. Start each with `if (car_multi_sim()) return;`. Split-screen has no delay (`0 ms`) to compensate anyway.
2. **Limit the catching up (`src/app.c`, `local_race_frame()`).** Clamp `dt` and step the physics from a fractional accumulator, 2 steps a frame at most. A slow frame then does not turn into a burst of speed.
3. **Clear `c->impact` for seats `2P–4P` (`src/app.c`).** `snd_update()` only looks at `G.local_car[0]`, so `G.local_car[p].impact` (`p > 0`) stays set after the first bump, and the CPU driver and the rumble see a crash that never ends. Set `if (p > 0) G.local_car[p].impact = 0.0f;` in each step.
4. **Draw less far (`#ifdef __SWITCH__`).** With 3 or 4 views the Switch build shortens the draw distance a little, which `switch-mesa` needed for a steady pace. `deko3d` holds 60 FPS ([`DEKO3D_SWITCH.md`](../platforms/DEKO3D_SWITCH.md)).
5. **Sound and blinking for each seat (`v1.2.1`).**
   - **Sound (`src/sound.c`, `src/app.c`):** every player has their own engine, gear shift, turbo and effects, placed left or right. The chimes of the turn signs are off in split-screen, since several at once clash.
   - **Other cars on one screen (Full, `local_sounds()` in `src/app.c`):** NPC Versus and watched races play the driven or followed car and the three nearest others, by their distance and side from the camera (`snd_from_ear()`, `snd_level_at()`). Every car has a sound bank of its own for the whole race, so none changes its samples on the way. `snd_around()` says whose tyres, brakes, hits, wind and traffic are heard. `VOLUME > OTHER CARS` is `snd_set_others()`. Story rivals and the cars of LAN and online versus are not heard: the game does not know their revs.
   - **HUD layout:** split views use the default places of consoles and touch keys (`hud_options(1)`), not the player's `KEY LAYOUT`, which is made for a full screen.
   - **Blinking (`src/hud.c`):** `sign_shown[4]`, `sign_t[4]` and `mark_state[4][4]` go by `meter_slot_cur & 3`. With one shared timer the signs and rival markers blinked `2×–4×` too fast.

## 6. Checking it without a window (Linux)

Use a copy of `output/save/`, never the real one:

```bash
cp -r output/save /tmp/test_local_save

# 1. Local Multi Setup menu screenshot (1280x720)
SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_LOCAL_TEST=4:setup \
  MT3DX_SHOT=14 MT3DX_SHOT_DIR=/tmp/shots MT3DX_AUTOQUIT=16 \
  ./output/linux/Fura3DXPlus output/data --save /tmp/test_local_save --size 1280x720

# 2. 4P Split-Screen Race with full arcade HUD
SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_LOCAL_TEST=4:race \
  MT3DX_SHOT=20 MT3DX_SHOT_DIR=/tmp/shots MT3DX_AUTOQUIT=22 \
  ./output/linux/Fura3DXPlus output/data --save /tmp/test_local_save --size 1280x720

# 3. 2P & 3P Split-Screen Race layouts
SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_LOCAL_TEST=2:race MT3DX_AUTOQUIT=18 \
  ./output/linux/Fura3DXPlus output/data --save /tmp/test_local_save --size 1280x720
SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_LOCAL_TEST=3:race MT3DX_AUTOQUIT=18 \
  ./output/linux/Fura3DXPlus output/data --save /tmp/test_local_save --size 1280x720
```

## 7. Files

| File | What it does |
|---|---|
| [`src/car.h`](../../src/car.h), [`src/car.c`](../../src/car.c) | `car_sim_select(0..3)`, `SIM_SLOTS[]`, the `car_multi_sim()` guards |
| [`src/hud.h`](../../src/hud.h), [`src/hud.c`](../../src/hud.c) | `hud_set_slot(0..3)`, the negative `edge`, route boards and the 1 km warning for each seat |
| [`src/app.h`](../../src/app.h), [`src/app.c`](../../src/app.c) | `local_race_start()`, `local_race_frame()`, input and rumble for each seat, the platform flags, `MT3DX_LOCAL_TEST` |
| [`src/menu.h`](../../src/menu.h), [`src/menu.c`](../../src/menu.c) | `SELMENU_PLAY_TYPE`, `MENU_LOCAL_SETUP`, the split car select, the pause and finish boxes |
| [`platform/switch/main_switch.c`](../../platform/switch/main_switch.c) | `app_pad_only(1)`, `app_pad_pair_row(1)`, `nx_show_controller_support()`, rumble for each controller |
| [`platform/sdl2/main_sdl.c`](../../platform/sdl2/main_sdl.c) | Several gamepads and the keyboard on PC |
