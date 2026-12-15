# Tactical AI Racers & NPC Versus — Architecture & Fork Porting Guide

This guide documents **Fura3DXPlus**'s **Tactical Battle AI** (`src/ai.h`, `src/ai.c`), its zero-lag **Stanley + Yaw-Rate PD Steering Bridge** in `src/car.c`, the **WMMT 3DX+ Course HP Meta** tuning system, and the single-player **`NPC VERSUS`** mode — structured so you can port the full AI stack into other **Super3DX+** forks.

---

## 1. Architecture Overview

Each AI driver controls a **real recompiled `CMachine` physics instance** (not a scripted rail spline!), running the exact same tire, slipstream, weight-transfer, and collision physics as a human player:

```
┌──────────────────────────────────────────────────────────────────────────┐
│                        Per-Frame AI Loop (60 Hz)                         │
├──────────────────────────────────────────────────────────────────────────┤
│ 1. Road & Traffic Sensing (src/car.c)                                    │
│    • car_read_road(&road): reads live CMachine odo, sx, [sx_min, sx_max] │
│      and 3-horizon upcoming curvature (40 m / 85 m / 135 m) via          │
│      CSlitAdv::GetApproxPhi_Sporadically (f_89c86e8)                     │
│    • car_read_traffic_road(obs): reads active highway traffic (odo, sx,  │
│      speed, half_w_mm, len_mm) directly from CMachine/CGen road space    │
│    • Rival seats' road coordinates merged into obs[]                     │
│                                                                          │
│ 2. Tactical Decision Planner (src/ai.c -> ai_step())                     │
│    • Corner speed & inside-apex target (zero artificial sine wander!)    │
│    • 11-lane predictive traffic & oncoming-car avoidance + braking       │
│    • WMMT slipstream drafting, varied pull-out patience, left/right      │
│      passing preference, deliberate blocking/pinching & fork decisions   │
│    • Optional Arcade Boost (kicks in smoothly beyond 65 m behind leader) │
│    • Outputs: throttle, brake, target_sx (mm), steer_bias, urgency       │
│                                                                          │
│ 3. Critically-Damped Steering Controller (src/car.c -> car_update())     │
│    • car_set_ai_pilot(1, target_sx, steer_bias, urgency)                 │
│    • Zero-lag Stanley + road-tangent lookahead + yaw-rate PD controller  │
│      (replaces oscillating CMcPilot::Drive so cars hit 320+ km/h!)       │
└──────────────────────────────────────────────────────────────────────────┘
```

---

## 2. Why We Replaced `CMcPilot::Drive` with Stanley + Yaw-Rate PD

If you port AI into another Super3DX+ fork, **do not rely on the arcade's `yt::CMcPilot::Drive` for high-speed AI steering**:

- **The Problem:** At 280–325 km/h on Wangan/Yokohane, `CMcPilot::Drive` exhibits closed-loop steering phase lag plus an internal `2000 mm` wall-repulsion spring that fights lane targets — causing continuous left/right swerving that scrubs 15–30 km/h off top speed. Adding a low-pass filter after `CMcPilot::Drive` makes the phase lag worse (producing a ~1.5 Hz limit cycle).
- **The Solution (`src/car.c`, `if (P.ai_on && P.m)`):**
  - Reads exact `CMachine` road-space fields (`sx` at `P.m + 0x96c`, `sx_min` at `+0x97c`, `sx_max` at `+0x980`, car yaw `M16(P.m + 0xa94) + 0x8000`) and upcoming road tangent `road_phi_ahead(look_m * 1000.0f)`.
  - Computes a speed-invariant **Stanley lateral convergence angle**:
    `delta_lat = clamp(atan2f(ky * err_m, max(v, 18.0f)), -max_cut, +max_cut)`.
  - Adds **road-tangent lookahead** (`curve_lead`) and **yaw-rate derivative damping** (`P.ai_dpsi`) relative to the road tangent — eliminating straightaway hunting without any artificial lag.
  - Applies a last-resort guardrail cushion **only inside `950 mm`** of the wall so it never fights normal cruising lanes.
  - **Result:** 4–6× lower steering effort (`st = 0.02–0.09` on Wangan), zero straightaway swerving, and `ACE` reaching full `322+ km/h` top speed on Wangan Out.

---

## 3. Tactical Behaviors, Personalities & Pack Diversity

Every AI driver rolls fresh randomized human-like traits at `ai_reset()` each race:

| Trait | Range | Effect |
|---|---|---|
| `smoothness` | `0.0..1.0` | `0` = Rough / Snappy late-braker & decisive lane snaps; `1` = Smooth / Silky early-apex line. |
| `aggression` | `0.0..1.0` | `0` = Calm / Patient wide-margin driver; `1` = Aggressive tight-slicer, blocker & side-pincher. |
| `personality` | `-1.0..+1.0` | Straightaway / overall pace flair. |
| `corner_flair` | `-1.0..+1.0` | Independent cornering bravery vs caution (separate from straightaway pace). |
| `pref_lane` | `-0.82..+0.82` | Staggered per-seat open-highway cruising lane so bots fan out across lanes instead of forming a conga line. |
| `pass_dist_m` | `13..24 m` | Slipstream pull-out patience (impatient bots pull alongside early; patient bots draft closer before slingshotting). |
| `overtake_pref` | `-1` or `+1` | Natural left vs right bias when both passing lanes are open. |

- **Zero artificial wander:** All unprovoked sine-wave straightaway sway is removed — lateral movement only occurs for apexing corners, dodging traffic, drafting/overtaking, or deliberate strategic blocking/pinching.
- **Natural Pack Diversity:** Tightened slipstream lock width (`2.8 m`) and a looser `ARCADE` Versus Boost kick-in (`65 m` behind leader instead of `35 m`) allow authentic 20–70 m battles and breakaways instead of rubber-banding all 4 cars into one clump.

### 3.1 Junction Divider Protection & Stuck-Escape Maneuvers

To prevent bots from getting trapped behind ~100 km/h highway traffic or wedged against concrete junction splitters:

- **Decided-Branch Divider Protection:** `ai_step()` holds `a->jct_side` not only during the junction vote (`jct_state == 1`) but through the entire physical fork (`jct_state == 2` LEFT / `jct_state == 3` RIGHT), heavily penalizing lane candidates near or across the center fork nose until `jct_state == 0`.
- **Close-Range Traffic Blocking:** Any candidate lane with a traffic car within `clear_dz < 8.5 m` ahead is unconditionally marked `blocked = 1` (even when speed-matched at ~100 km/h) so bots switch lanes proactively rather than gluing to a slow bumper.
- **Multi-Cause Stuck Detector (`a->stuck_frames`):** After launch (`ticks > 110`), tracks three distinct stuck signatures:
  1. **Traffic-car bumper pin:** Traffic car directly ahead (`clear_dz < 7.5 m`, laterally overlapping) while depressed near/below traffic speed (`v < obs.speed + 12 m/s`, `v < 0.76 * expected_v`, `< 172 km/h`).
  2. **Divider / guardrail wedge:** Sustained wall scrape (`spark > 0.08` or `wall_hit > 0.05`) at depressed speed, or low speed (`v < 22 m/s`) outside tight hairpins.
  3. **True forward-progress stall:** Filtered road-odometer progress `prog_mps < 15 m/s` (catches geometry/divider snags even if wheel speed is non-zero).
- **Decisive Unstuck Escape (`a->escape_frames`, telemetry `esc=`):** Triggers within `0.17–0.33 s` (`stuck_frames >= 20`), scores left vs. right corridors (respecting decided `jct_side`, guardrails, and side traffic, flipping side on retry), executes a brief `10–19` frame lift/brake separation pulse (`escape_brake`) to unhook from the rear bumper or divider friction, then steers hard (`urgency = 1.0`, elevated `lat_mps`, proportional `steer_bias` up to `±0.36`) at full throttle into the clear lane — exiting early as soon as the car is clear and accelerating.

---

## 4. WMMT 3DX+ Course HP Meta & Difficulty Tuning Accuracy

`ai_pick_car()` in [`src/ai.c`](../../src/ai.c) selects random **standard** cars only (excluding hidden/secret `CARDB_HIDDEN` cars, using `used_mask` to prevent duplicates) and tunes each CPU to the **WMMT 3DX+ course HP meta** (adapted from the WMMT6 community HP guide to 3DX+'s **825 HP / 34-point Full Tune** table: `14=680, 15=700, 16=720, 17=740, 18=760, 19=780, 20=800, 21=810, 22=815, 23=820, 24=825 MAX`):

| 3DX+ Course / VS Ramp | Ideal 3DX+ Meta | `ideal_pw` Step |
|---|---|---|
| **C1** (ramps `0..3`) | `700–720 HP` | `15` or `16` |
| **New Belt In — Ariake** (ramp `4`) | `760 HP` | `18` |
| **New Belt Out — Kiba** (ramp `5`) | `825 HP max` *(WMMT6 840)* | `24` |
| **Wangan** (ramps `6..9`) & **Yokohane** (ramps `10..13`) | `825 HP max` *(WMMT6 840)* | `24` |
| **Osaka** (ramp `14`) | `760 HP` | `18` |
| **Hakone Outward / Up** (ramp `15`) | `760 HP` | `18` |
| **Hakone Homeward / Down** (ramp `16`) | `740 HP` | `17` |
| **Nagoya** (ramp `17`) | `800 HP` | `20` |
| **Fukuoka** (ramps `18..21`) | `740 HP` | `17` |

### Difficulty-Scaled Accuracy (Symmetric Overshoot OR Undershoot)

| Difficulty | Local Match Total Pts | NPC VS Total Pts | Accuracy Around Course Ideal |
|---|---|---|---|
| **ACE** | `34` (exact Full Tune) | `34` | `±0` (exact course HP meta) |
| **EXPERT** | `33..34` | `31..34` | `±1` power step |
| **HARD** | `31..34` | `26..32` | `±2` power steps |
| **NORMAL** | `29..33` | `18..26` | `±3` power steps |
| **EASY** | `28..31` | `8..16` | `±5` power steps (can over-power C1 or under-power Wangan) |

In Local Match (`local_match = 1`), power is always floored at `pw >= 14` (`680 HP`, matching original arcade Full Tune).

---

## 5. Single-Player `NPC VERSUS` Mode

- Added as the **3rd disc** in `MENU_VS_SEL` alongside `LAN versus` and `Server versus` (with matching baked disc art via [`tools/pack_fura_discs.py`](../../tools/pack_fura_discs.py)).
- Opens `MENU_NPC_VS` (`draw_optlist`) to choose:
  - `RIVALS`: `1`, `2`, or `3` CPU opponents
  - `DIFFICULTY`: `EASY`..`ACE`
  - `VERSUS BOOST`: `OFF` / `ARCADE`
  - `DISTANCE`: `3..50 km`
  - `TIME`: `MORNING` / `NIGHT` / `RANDOM`
- Runs full-screen using the player's saved garage car (aero, wheels, tune, custom meter) and the native arcade Versus HUD (`hud_set_vs`), powered by the exact same `SIM_SLOTS[0..n-1]` loopback link as Local Multi (`G.local_npc_mode = 1`, `G.local_full_1p = 1`).

---

## 6. Porting Checklist for Other Super3DX+ Forks

1. **Physics Bridge (`src/car.h`, `src/car.c`):**
   - Port `car_road_info`, `car_ai_obs`, `car_read_road()`, `car_read_traffic_road()`, `car_set_ai_pilot()`, and the `if (P.ai_on && P.m)` Stanley + yaw-rate PD block in `car_update()`.
   - Verify the recompiled function address `f_89c86e8` (`CSlitAdv::GetApproxPhi_Sporadically`) is mapped in `src/phys/rc_addr.h` (it already is in Super3DX+ builds via `tools/recomp/`).
2. **AI Engine (`src/ai.h`, `src/ai.c`):**
   - Copy `src/ai.h` and `src/ai.c` directly and add `src/ai.c` to `build.py` (and `platform/switch/Makefile` automatically picks up `src/*.c`).
3. **App & Menu Integration (`src/app.c`, `src/menu.h`, `src/menu.c`):**
   - Wire `ai_reset()` in `local_race_start()`, `ai_pick_car()` (passing `G.local_ramp`) in seat setup, and `ai_step()` + `car_set_ai_pilot()` inside `local_race_frame()`.
   - Add `MENU_VS_NPC` to `MENU_VS_SEL` and `MENU_NPC_VS` setup screen.

---

## 7. Verification Benchmarks (Headless Linux)

Use the built-in 4-CPU benchmark (`EASY` vs `NORMAL` vs `HARD` vs `ACE`, `BOOST=OFF`) with `MT3DX_AI_LOG=1` to verify course HP meta, speed ordering, low steering effort `st`, and natural pack spread:

```bash
cp -r output/save /tmp/test_ai_save

# Wangan Out (ramp 6: ACE = power 24 / 825 HP, peak 320+ km/h, low st)
SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_AI_LOG=1 \
  MT3DX_LOCAL_TEST=4:cpu_bench MT3DX_BENCH_RAMP=6 MT3DX_AUTOQUIT=45 \
  ./output/linux/Fura3DXPlus output/data --save /tmp/test_ai_save --size 320x180 2>&1 \
  | grep -E "versus pcb|ai_bench"

# C1 Inner (ramp 0: ACE = power 15..16 / 700-720 HP)
SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_AI_LOG=1 \
  MT3DX_LOCAL_TEST=4:cpu_bench MT3DX_BENCH_RAMP=0 MT3DX_AUTOQUIT=45 \
  ./output/linux/Fura3DXPlus output/data --save /tmp/test_ai_save --size 320x180 2>&1 \
  | grep -E "versus pcb|ai_bench"

# Quick HP checks: Ariake (4 -> 760 HP), Kiba (5 -> 825 HP), Hakone Up (15 -> 760 HP), Down (16 -> 740 HP)
for r in 4 5 15 16; do
  SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_LOCAL_TEST=4:cpu_bench \
    MT3DX_BENCH_RAMP=$r MT3DX_AUTOQUIT=16 \
    ./output/linux/Fura3DXPlus output/data --save /tmp/test_ai_save --size 320x180 2>&1 | grep "versus pcb"
done
```

---

## 8. Reference Files in Fura3DXPlus

| File | Role |
|---|---|
| [`src/ai.h`](../../src/ai.h), [`src/ai.c`](../../src/ai.c) | 5-layer tactical AI, personality/pack diversity, 3DX+ course HP meta (`ai_course_ideal_pw`), `ai_pick_car()` |
| [`src/car.h`](../../src/car.h), [`src/car.c`](../../src/car.c) | `car_read_road()`, `car_read_traffic_road()`, `car_set_ai_pilot()`, Stanley + yaw-rate PD controller |
| [`src/app.c`](../../src/app.c) | `NPC VERSUS` launch, `ai_step()` loop, `MT3DX_AI_LOG` & `MT3DX_BENCH_RAMP` benchmark hooks |
| [`src/menu.h`](../../src/menu.h), [`src/menu.c`](../../src/menu.c) | `MENU_VS_NPC` disc & `MENU_NPC_VS` setup screen |
| [`tools/pack_fura_discs.py`](../../tools/pack_fura_discs.py) | Baked `NPC versus` arcade disc & topbar headline |
