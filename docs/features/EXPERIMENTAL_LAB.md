# Experimental Lab (`v1.2.0`)

**Status:** Implemented & Verified (Linux tested; cross-platform source ready for Switch & Android).

---

## Overview

**Experimental Lab** is a sandboxed pre-race physics, scale, and chaos playground accessible from the **PLAY** hub (`SELMENU_PLAY_TYPE`: `SINGLE PLAYER` | `LOCAL MULTI` | **`EXPERIMENTAL LAB`**).

### Supported Local Modes (Story Mode Excluded)
1. **Local Split-Screen (2P–4P)**
2. **1P vs AI (`NPC VERSUS`)**
3. **Time Attack** *(sandboxed — never overwrites real leaderboards/records)*
4. **Free Drive** *(local solo highway)*

### Strict Sandboxing & Zero Performance Overhead
- **Zero overhead in normal play:** When `LAB.active == 0`, every hook short-circuits on a single branch (`0.000 ms`).
- **Zero overhead in Lab play:** Car scaling (`lab_scale_mat`) scales only the 3×3 basis columns of each car's transform matrix (keeping tires anchored at `y = 0` and lighting normals un-distorted). Physics modifiers operate directly on `CMachine` world (`0xab0..0xab8`) and car-local (`0xac8..0xad0`) linear momentum + `CEulerGeoAngle` yaw inverse inertia (`0x7a4`) with zero per-frame heap allocations.
- **Scaled Hitboxes, Shadows & Visual Effects:** Player, rival, and traffic shadows and `CHitDriver` collision hitboxes scale with car size (using a pre-allocated `64 × 0x48` pool created at `car_start()`, capped at `1.55×` expansion on giant cars to prevent narrow-lane wall pinching, plus a turn-wall anti-fly & `NaN`/`Inf` recovery guard). Exhaust backfire, tire marks, headlight pools/flares, tail-lamp trails, neon underglow, and oncoming vehicle lamps also scale proportionally with car size.
- **Save safety:** `records_save()` and `garage_save()` immediately return when `G.menu.lab_active` is set, so Experimental Lab runs never pollute Time Attack records, Garage Odometer, Story progress, or Versus Stars.

---

## Presets & Sliders (`MENU_LAB`)

| Row | Options |
|---|---|
| **GAME MODE** | `LOCAL SPLIT-SCREEN`, `1P VS AI`, `TIME ATTACK`, `FREE DRIVE` |
| **PRESET** | `CUSTOM`, `MICRO RC`, `GIANT CARS`, `NO PENALTY`, `HYPER SPEED`, `ICE DRIFT`, `SLOW-MO CHAOS` |
| **PLAYER CAR SIZE** | `35% (MICRO)` .. `225% (GIANT)` (also scales Hood Cam mount height cleanly) |
| **RIVAL / TRAFFIC SIZE** | `MATCH PLAYER`, `35% (MICRO)` .. `200% (GIANT)` |
| **CAMERA SCALE** | `SCALE WITH CAR` (car normal, world scales) or `FIXED (NORMAL)` (normal camera for tiny RC / giant car look) |
| **SPEED PENALTY** | `NORMAL`, `REDUCED (50%)`, `NONE (0%)`, `BOUNCE BOOST` |
| **POWER / TOP SPEED** | `50%` .. `200% (HYPER)` (up to ~600 km/h, safely capped for road-spline stability) |
| **TIRE GRIP** | `ICE (35%)`, `SLIPPERY (65%)`, `NORMAL`, `SUPER GRIP`, `RAILS (200%)` |
| **TURNING** | `50% (HEAVY)`, `75% (WIDE)`, `100% (NORMAL)`, `135% (SHARP)`, `175% (RAZOR)`, `225% (MONSTER)` |
| **GAME SPEED** | `50% (SLOW-MO)` .. `150% (TURBO)` |
| **TRAFFIC** | `NORMAL`, `OFF (EMPTY ROAD)` |

Selecting any preset populates all sliders automatically; adjusting any slider manually switches `PRESET` to `CUSTOM`.

---

## Key Files
- [`src/car.h`](../../src/car.h), [`src/car.c`](../../src/car.c) — `car_lab_cfg`, `car_lab_set()`, `car_lab_reset()`, `lab_scale_cam()` (projective-similarity camera eye scaling vs `FIXED (NORMAL)` RC/Giant look), rigid-body linear momentum modifiers (`0xab0..0xab8`, `0xac8..0xad0`, `M_ENGINE + 8`), `CEulerGeoAngle` (`0x7a4`) turning sharpness, pre-allocated scaled `CHitDriver` hitbox pool (capped at `1.55×`), and turn-wall anti-fly / `NaN` recovery guard.
- [`src/menu.h`](../../src/menu.h), [`src/menu.c`](../../src/menu.c) — 3-disc `SELMENU_PLAY_TYPE` hub (`EX_DISC + 23`), `MENU_LAB` (`lab_rows`, `lab_apply_preset`, `lab_step`, `draw_lab`), `menu_lab_apply()`, and strict Lab-only isolation across all menu transitions.
- [`src/app.c`](../../src/app.c), [`src/render.c`](../../src/render.c) — `lab_scale_mat()` in single-player and local split-screen renderers, scaled shadows/exhaust/tire marks/headlights/tail trails/neon/oncoming lamps, `sim_speed` accumulator scaling, `menu_lab_apply()` / `car_lab_reset()`, and `records_save()` / `garage_save()` sandbox guards.
- [`tools/pack_fura_discs.py`](../../tools/pack_fura_discs.py) — Baked `Experimental Lab` disc (`EX_DISC + 23`) and topbar headline (`EX_TITLE + 38`).
