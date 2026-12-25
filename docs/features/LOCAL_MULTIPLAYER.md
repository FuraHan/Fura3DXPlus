# Local Split-Screen Multiplayer (2P–4P) — Architecture & Fork Porting Guide

This guide documents **Fura3DXPlus**'s **2P / 3P / 4P Local Split-Screen Multiplayer** engine, full arcade per-viewport HUD, multi-platform controller adaptation (PC + Nintendo Switch + future handhelds/consoles), and how to incorporate it into other **Super3DX+** forks.

---

## 1. Architecture Overview

In the original arcade cabinet, each seat runs its own i386 `CMachine` physics image and exchanges `CAR_LINK_PACKET` (`0x278` bytes) over the cabinet network link (`CLinx`). Rather than faking split-screen with a single physics world, Fura3DXPlus runs **2 to 4 isolated recompiled physics slots** inside one process and connects them via a **zero-latency in-memory loopback cabinet link**:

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

### Core Engine Primitives Added

| Component | File(s) | Responsibility |
|---|---|---|
| Multi-instance physics slots | [`src/car.h`](../../src/car.h), [`src/car.c`](../../src/car.c) | `car_sim_select(0..3)` swaps the active recompiled `rc_mem` / `P` simulation state across 4 independent `SIM_SLOTS[]`. `car_multi_sim()` detects active split-screen (`SIM_SLOTS[1].inited != 0`). |
| 4-slot GPU HUD meter cache | [`src/hud.h`](../../src/hud.h), [`src/hud.c`](../../src/hud.c) | `hud_set_slot(0..3)` caches each player's car-specific tachometer, speedometer, and boost gauge textures so 4 different cars render simultaneously with zero disk reloads. |
| Negative-`edge` viewport scaling | [`src/hud.c`](../../src/hud.c) | `hud_wide_layout()` scales narrow 2P (`640×720`) viewports proportionally so circular gauges stay 1:1 and corner anchors never clip. |
| Per-slot junction arrows | [`src/app.c`](../../src/app.c), [`src/hud.c`](../../src/hud.c) | `junction_step_slot(p, ...)` / `junction_draw_slot(p, ...)` maintain independent route-choice boards and outline flares per seat so multi-slot updates never overwrite or double-trigger each other. |
| Per-player input & rumble | [`src/app.h`](../../src/app.h), [`src/app.c`](../../src/app.c) | `app_input_p(p, ...)`, `app_axis_p(p, ...)`, `app_rumble_p(p, &lo, &hi)`, `app_set_pad_info(slot, name)`, `app_local_active()`. |
| Platform capability flags | [`src/app.h`](../../src/app.h), [`src/menu.h`](../../src/menu.h) | `app_pad_only(on)`, `app_pad_pair_row(on)`, `app_pad_pair_req(&min, &max)`. |

---

## 2. Split-Screen Layouts & View Modes

| Mode | Viewport Geometry (1280×720 reference) | Notes |
|---|---|---|
| **2P** | Left (`640×720`) / Right (`640×720`) | Side-by-side vertical split; `hud_wide_layout()` applies negative-`edge` proportional scaling. |
| **3P** | Top-Left (`640×360`) / Top-Right (`640×360`) / Bottom-Full (`1280×360`) | 2-top + 1-bottom 3-way layout giving 3P the full bottom half. |
| **4P** | 2×2 Grid (`640×360` each) | `1P` top-left, `2P` top-right, `3P` bottom-left, `4P` bottom-right. |
| **Tabletop Mode (`SCREEN LAYOUT: TABLETOP`)** | `2P` vertical `±90°` face-to-face; `3P`/`4P` bottom row `0°`, top row `180°` | Rotated offscreen FBO blit (`SIDES.prog`, zero new shaders) + per-seat resized touch controls, `TOUCH GAS: AUTO`, multi-touch pointer locking, and shared center `||` Pause button — see [`ANDROID.md`](../platforms/ANDROID.md). |
| **View Mode = `AUTO (1P FULL)`** | Full-screen `1P` when `local_humans <= 1` | Lets a single human race 1–3 Local Multi CPUs full-screen, or switch to `SPLIT ALL` to see every seat. |
| **View Mode = `SPECTATE`** (`v1.5.0`, in place of `AUTO` with `0` humans) | Full-screen Free Cam | Watch the CPUs race with one free or following camera and change the car it follows: [`CAMERA_MODES.md`](CAMERA_MODES.md) §6. The screens before the race stay split. |

---

## 3. Full Arcade Local Match Flow

1. **Play Mode Hub (`SELMENU_PLAY_TYPE`):** Appears after title/start when choosing between **Single Player**, **Local Multi**, and **Experimental Lab** (uses custom baked arcade discs in `menu_extra.bin`; see [`UI_REFERENCE.md`](../dev/UI_REFERENCE.md)).
2. **Local Multiplayer Setup (`MENU_LOCAL_SETUP`):** Built with `draw_optlist()` (`orow`) for full controller/touch/mouse parity:
   - `NPC VERSUS` (since `v1.3.4`; it was a disc on the versus select): one human against CPU rivals (see [`AI_NPC.md`](AI_NPC.md)); BACK returns to this screen
   - `PLAYERS`: `2P`, `3P`, `4P`
   - `HUMAN PLAYERS`: `0..PLAYERS` (remaining seats become Tactical AI; `0` = all CPU, to watch)
   - `1P CPU LEVEL` to `4P CPU LEVEL` (`v1.5.0`), one row for each CPU seat: `EASY`, `NORMAL`, `HARD`, `EXPERT`, `ACE`, `RANDOM` (one of the five, shown nowhere; drawn again for `NEW RACE`, kept for `RESTART`)
   - `VERSUS BOOST`: `OFF` (pure pace) / `ARCADE` (the arcade's own help for the car behind, for humans too; CPUs: [`AI_NPC.md`](AI_NPC.md) §3.6)
   - `VIEW MODE`: `SPLIT ALL` / `AUTO (1P FULL)`, with `0` humans `SPLIT ALL` / `SPECTATE`
   - `DISTANCE`: `3 km`, `5 km`, `10 km`, `15 km`, `30 km`, `50 km`
   - `TIME`: `MORNING`, `NIGHT`, `RANDOM`
   - `P1 INPUT` *(PC only; hidden when `app_pad_only(1)` is set)*: `KB + PAD`, `KB ONLY`, `PAD ONLY`
   - `PAIR CONTROLLERS` *(shown when `app_pad_pair_row(1)` is set, e.g. Switch)*: Launches native Horizon OS controller grip/order pairing applet (`hidLaShowControllerSupport`)
3. **Simultaneous Split Car & Transmission Select:** Each human seat runs its own `menu_state` (`G.local_menu[0..3]`) inside its viewport; CPU seats auto-pick standard non-hidden cars via `ai_pick_car()` with no duplicate models.
4. **Arcade Area Vote (`MENU_VS_AREA`):** Human seats vote for any course or `Omakase` (Random). CPU seats automatically vote `Omakase`, so in **All-CPU mode** the 20 s vote resolves immediately into the arcade random map reveal.
5. **4-Way Arcade Tuning Showcase (`MENU_SETTING`):**
   - Local Match enforces a **680 HP floor (`pw >= 14`, like arcade Full Tune)** so every human and CPU car starts competitive.
   - In All-CPU mode, the 4-way tuning screen showcases all 4 spinning 3D cars, live HP, `DG..HG` badge, and Power/Handling bars for 3 seconds (skippable with `OK`).
6. **Synchronized Race:**
   - **Countdown & Audio:** Plays full arcade `3 - 2 - 1 - GO` sound cues, `TIME EXTEND`, route-sign SE, and triggers the **1 km remaining warning (`approach4`) from a single source at a time** so overlapping viewports don't distort audio.
   - **Last Stretch (`Keep going!` / `Don't get caught!`):** Shown across **all** seats (`1st` through `4th`), with the large remaining-meter readout rendered cleanly.
   - **Always-Available Pause (Including Full-CPU Mode):** Any human seat — and **always `1P` / controller `+` (`START`) or keyboard `P`**, even when `local_humans == 0` — can pause the race. The pause overlay shows **who paused** (`1P PAUSED`, `2P PAUSED`, etc.) and matches the standard Pause menu: `CONTINUE`, `RESTART`, `NEW RACE`, `EXIT`.
   - **Arcade Finish Sequence:** On race completion, HUD hides cleanly, each seat displays the authentic placement overlay (`1ST/4`, `2ND/4`, etc.) with a natural delay before presenting the post-race dialog (`NEW RACE`, `RESTART`, `EXIT` — `NEW RACE` takes `CONTINUE`'s slot so players can re-pick cars/courses without exiting to the main menu).

---

## 4. Multi-Platform Adaptation Rules (PC vs. Switch vs. Future Consoles)

When porting Local Multi into another fork, keep `src/` strictly platform-neutral using `src/app.h` capability flags:

1. **Desktop (`platform/sdl2/main_sdl.c`):**
   - Supports keyboard + multiple SDL gamepads (`KB + PAD`, `KB ONLY`, `PAD ONLY`).
   - Routes pad slot `0..3` to players depending on `app_p1_input_mode()`.
2. **Nintendo Switch & Handhelds (`platform/switch/main_switch.c`):**
   - Calls `app_pad_only(1)` after `app_init()`: locks P1 to Pad 1, hides `P1 INPUT` keyboard rows, and maps physical Switch controller slots `0..3` directly to `1P..4P` (`Handheld` / `No1`..`No4`).
   - Calls `app_pad_pair_row(1)` and polls `app_pad_pair_req(&min, &max)` on the main thread to invoke `hidLaShowControllerSupport()` (pausing audio & HD rumble, re-opening SDL pads and HD rumble handles on return, and resetting frame `last = now_s()`).
   - Periodically publishes live controller names (`HANDHELD`, `PRO CONTROLLER`, `DUAL JOY-CON`, `JOY-CON (L/R)`) via `app_set_pad_info(slot, name)`.

---

## 5. Handheld / Console Split-Screen Performance & Stability Fixes

If you port split-screen to Switch or another resource-constrained handheld, **do not skip these four fixes** (all verified on real Switch hardware):

1. **Guard Single-Instance Network / Camera Loggers with `car_multi_sim()` (`src/car.c`):**
   - Upstream `car.c` has static netcode lag-compensation hooks (`lx_override`, `rx_*`, `vs_contact_log`) and a camera blackbox writer (`MT3DX_BBTEST` / `blackbox`) that assume a single car instance.
   - In local lockstep split-screen (`0 ms` latency), those statics collide across `SIM_SLOTS[0..3]` and hammer synchronous SD-card writes on Switch, causing severe slowdowns/speedups! Guard all of them with `if (car_multi_sim()) return;`.
2. **Drift-Free Clamped Fractional Frame Accumulator (`src/app.c` `local_race_frame()`):**
   - Clamp incoming `dt` and step the multi-slot simulation with a clean fractional accumulator (capped at max 2 steps/frame) so temporary GPU dips never cause multi-frame speedup bursts.
3. **Clear `c->impact` on Seats `2P–4P` (`src/app.c`):**
   - `snd_update()` only runs on `G.local_car[0]`, so `G.local_car[p].impact` (`p > 0`) would otherwise stay latched forever after a single bump (causing false infinite collision counts for AI/rumble). Explicitly clear `if (p > 0) G.local_car[p].impact = 0.0f;` each sim tick.
4. **Scale Split-Screen Draw Range on Constrained GPUs (`#ifdef __SWITCH__`):**
   - Reduce far draw distance modestly during 3P/4P multi-viewport rendering on Switch so `switch-mesa` sustains smooth frame pacing (native `deko3d` runs at locked 60 FPS; see [`DEKO3D_SWITCH.md`](../platforms/DEKO3D_SWITCH.md)).
5. **Per-Player Split-Screen Audio & Per-Slot HUD Blink Isolation (`v1.2.1`):**
   - **Multi-player audio (`src/sound.c`, `src/app.c`):** Every active split-screen player gets independent engine RPM synthesis, gear-shift cues, turbo blow-off, and stereo-panned FX (with clashing turn-sign chimes muted in split-screen so simultaneous warnings do not overlap harshly).
   - **Per-slot HUD blink timers (`src/hud.c`):** `sign_shown[4]`, `sign_t[4]`, and `mark_state[4][4]` are indexed by `meter_slot_cur & 3` so hairpin/caution signs and rival markers blink at authentic 1× arcade speed instead of `2×–4×` faster in split-screen.

---

## 6. Verification Suite (Headless Linux)

All Local Multi flows can be verified headlessly without a window popup (always use a `/tmp` copy of `output/save/`):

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

---

## 7. Reference Files in Fura3DXPlus

| File | Role |
|---|---|
| [`src/car.h`](../../src/car.h), [`src/car.c`](../../src/car.c) | `car_sim_select(0..3)`, `SIM_SLOTS[]`, `car_multi_sim()` guards |
| [`src/hud.h`](../../src/hud.h), [`src/hud.c`](../../src/hud.c) | `hud_set_slot(0..3)` 4-slot meter cache, negative-`edge` scaling, per-slot junction & 1 km HUD |
| [`src/app.h`](../../src/app.h), [`src/app.c`](../../src/app.c) | `local_race_start()`, `local_race_frame()`, per-seat input/rumble, capability flags, `MT3DX_LOCAL_TEST` |
| [`src/menu.h`](../../src/menu.h), [`src/menu.c`](../../src/menu.c) | `SELMENU_PLAY_TYPE`, `MENU_LOCAL_SETUP`, simultaneous split car select, pause/finish overlays |
| [`platform/switch/main_switch.c`](../../platform/switch/main_switch.c) | `app_pad_only(1)`, `app_pad_pair_row(1)`, `nx_show_controller_support()`, per-slot HD Rumble |
| [`platform/sdl2/main_sdl.c`](../../platform/sdl2/main_sdl.c) | Desktop multi-pad + keyboard P1 routing |
