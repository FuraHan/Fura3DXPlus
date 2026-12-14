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
- **Zero overhead in Lab play:** Car scaling (`lab_scale_mat`) scales only the 3×3 basis columns of each car's transform matrix (keeping tires anchored at `y = 0` and lighting normals un-distorted); physics modifiers operate directly on `CMachine` displacement/RPM with no heap allocations or extra draw calls.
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
- `src/car.h`, `src/car.c` — `car_lab_cfg`, `car_lab_set()`, `car_lab_reset()`, `lab_scale_cam()` (projective-similarity camera eye scaling around the car's ground origin across all camera modes so the car stays normal-sized on screen while the world scales), and smooth rigid-body linear momentum modifiers operating on both world (`P.m + 0xab0..0xab8`, `inv_mass` at `P.m + 0x68`) and car-local (`P.m + 0xac8..0xad0`, `-lat`/`-fwd` in `mm/s`) momentum plus engine RPM (`P.m + M_ENGINE + 8`).
- `src/menu.h`, `src/menu.c` — 3-disc `SELMENU_PLAY_TYPE` hub (`EX_DISC + 23`), `MENU_LAB` (`lab_rows`, `lab_apply_preset`, `lab_step`, `draw_lab`), `menu_lab_apply()`, and strict Lab-only isolation across all menu transitions.
- `src/app.c` — `lab_scale_mat()` in single-player and local split-screen renderers, `sim_speed` accumulator scaling, `menu_lab_apply()` at race launch / `car_lab_reset()` on every race exit, and `records_save()` / `garage_save()` sandbox guards.
- `tools/pack_fura_discs.py` — Baked `Experimental Lab` disc (`EX_DISC + 23`) and topbar headline (`EX_TITLE + 38`).
