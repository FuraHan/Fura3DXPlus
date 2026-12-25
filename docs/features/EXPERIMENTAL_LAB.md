# Experimental Lab (`v1.2.0`)

**Status:** works, tested on Linux. The same code builds for Switch and Android. Full edition only.

## Overview

The Lab is a place to change the size of cars and the physics before a race. It is on the **PLAY** screen (`SELMENU_PLAY_TYPE`), beside `SINGLE PLAYER` and `LOCAL MULTI`.

It covers four modes: local split-screen (2 to 4 players), one player against a CPU (`NPC VERSUS`), Time Attack, and Free Drive alone. Story is left out.

### Nothing carries over

- **Records:** `records_save()` and `garage_save()` return at once while `G.menu.lab_active` is set. Lab runs change no Time Attack records, garage odometer, story progress or versus stars.
- **Normal play:** with `LAB.active == 0` every hook stops at a single branch, which costs no measurable time.

### How it works

- **Size:** `lab_scale_mat()` scales the 3x3 part of each car's matrix. The tyres stay on the road (`y = 0`) and the lighting stays right.
- **Physics:** the sliders change `CMachine`'s momentum, in the world (`0xab0..0xab8`) and along the car (`0xac8..0xad0`), and the inertia `CEulerGeoAngle` turns with (`0x7a4`). Nothing is allocated while you drive.
- **Hitboxes and shadows** scale with the player's car, the rivals and the traffic. The `CHitDriver` hitboxes come from a pool of `64 × 0x48` bytes made in `car_start()`. They grow to `1.55×` at most, so that a giant car does not get stuck between the walls of a narrow road. A guard catches cars that a wall would throw into the air, and `NaN` / `Inf` values.
- **Effects** scale too: exhaust flames, tyre marks, headlight pools and flares, tail lamp trails, neon, and the lamps of oncoming cars.

## Presets and sliders (`MENU_LAB`)

| Row | Options |
|---|---|
| `GAME MODE` | `LOCAL SPLIT-SCREEN`, `1P VS AI`, `TIME ATTACK`, `FREE DRIVE` |
| `PRESET` | `CUSTOM`, `MICRO RC`, `GIANT CARS`, `NO PENALTY`, `HYPER SPEED`, `ICE DRIFT`, `SLOW-MO CHAOS` |
| `PLAYER CAR SIZE` | `35% (MICRO)` to `225% (GIANT)`. The Hood Cam's height follows |
| `RIVAL / TRAFFIC SIZE` | `MATCH PLAYER`, `35% (MICRO)` to `200% (GIANT)` |
| `CAMERA SCALE` | `SCALE WITH CAR`: the car looks normal and the world changes size. `FIXED (NORMAL)`: the camera stays, so the car looks tiny or giant |
| `SPEED PENALTY` | `NORMAL`, `REDUCED (50%)`, `NONE (0%)`, `BOUNCE BOOST` |
| `POWER / TOP SPEED` | `50%` to `200% (HYPER)`: about 600 km/h at most, where the road tracking still holds |
| `TIRE GRIP` | `ICE (35%)`, `SLIPPERY (65%)`, `NORMAL`, `SUPER GRIP`, `RAILS (200%)` |
| `TURNING` | `50% (HEAVY)`, `75% (WIDE)`, `100% (NORMAL)`, `135% (SHARP)`, `175% (RAZOR)`, `225% (MONSTER)` |
| `GAME SPEED` | `50% (SLOW-MO)` to `150% (TURBO)` |
| `TRAFFIC` | `NORMAL`, `OFF (EMPTY ROAD)` |

A preset sets every slider. Moving a slider afterwards changes `PRESET` to `CUSTOM`. The list scrolls; `LAUNCH` is a pill in the bottom bar (UP from the first row reaches it).

## Files

| File | What it does |
|---|---|
| [`src/car.h`](../../src/car.h), [`src/car.c`](../../src/car.c) | `car_lab_cfg`, `car_lab_set()`, `car_lab_reset()`; `lab_scale_cam()` for the camera; the momentum changes (`0xab0..0xab8`, `0xac8..0xad0`, `M_ENGINE + 8`) and the turning (`0x7a4`); the hitbox pool (`1.55×`) and the guards |
| [`src/menu.h`](../../src/menu.h), [`src/menu.c`](../../src/menu.c) | The third disc on `SELMENU_PLAY_TYPE` (`EX_DISC + 23`); `MENU_LAB` (`lab_rows`, `lab_apply_preset`, `lab_step`, `draw_lab`); `menu_lab_apply()`. Lab settings are dropped when you leave for any other mode |
| [`src/app.c`](../../src/app.c), [`src/render.c`](../../src/render.c) | `lab_scale_mat()` for one player and for split-screen, the scaled effects, `sim_speed` for the game speed, calls to `menu_lab_apply()` and `car_lab_reset()`, the guards in `records_save()` and `garage_save()` |
| [`tools/pack_fura_discs.py`](../../tools/pack_fura_discs.py) | The disc (`EX_DISC + 23`) and the headline (`EX_TITLE + 38`) |
