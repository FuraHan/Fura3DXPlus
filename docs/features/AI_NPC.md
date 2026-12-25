# Tactical AI Racers & NPC Versus — Architecture & Fork Porting Guide

This guide documents **Fura3DXPlus**'s CPU drivers (`src/ai.h`, `src/ai.c`): how they see the road, steer, attack and defend, their levels and styles, their tuning, and the single-player **`NPC VERSUS`** mode. It is written so that you can port them into other **Super3DX+** forks.

---

## 1. Architecture Overview

Each AI driver controls a **real recompiled `CMachine` physics instance** (not a scripted rail spline), with the same tyres, slipstream, weight transfer and collisions as a human player. Every frame (60 Hz):

1. **Sense** (`src/car.c`)
   - `car_read_road()`: where the car is, and the **300 m ahead** in samples of 10 m: left wall, right wall, bend, and what stands between the walls (bridge piers, toll gates). See §3.1.
   - `car_read_traffic_road()`: every traffic car's place, size and real speed. The speed is measured from how far the car came since the last step, because the stored one is wrong while it is being pushed.
   - The rivals' places are added to the same list (`src/app.c`).
2. **Decide** (`ai_step()`, `src/ai.c`)
   - The lane it would like: its own on a free road, the leader's side at a split, or the one its attack or defence asks for (§3.3).
   - The **path**: the cheapest way through the road ahead that stays near that lane (§3.2).
   - The speed: the lowest of what the bends allow, what the path allows, and a traffic car in front when there is no way past. Another racer never makes it brake.
3. **Steer** (`wheel()`, `src/ai.c`): the wheel angle the path needs (§2). `car_set_ai_pilot()` in `src/car.c` hands it to the arcade car.

Used by NPC Versus, the CPU seats of Local Multi, the Free Cam's `AUTO: CPU` and the AI driver of LAN versus. Story, Ghost Battle and 10 outrun keep the arcade's own rivals. Lite has no AI.

---

## 2. How It Steers

**Do not use the arcade's own pilot** (`yt::CMcPilot::Drive`) at race speed: at 280 to 325 km/h it swerves left and right, because it reacts late and a spring inside it pushes away from walls that are still 2 m off.

The car was measured instead, on itself and on the arcade's ghosts. `src/ai.c` has the numbers under "how the car goes round":

- A car goes round a bend as hard as it **slides**, the angle between where it points and where it goes. `SLIDE_F` / `SLIDE_A` is that curve, up to 46 m/s² at 38°.
- The nose turns with the wheel, at most `min(1.67, 65 / speed)` rad/s, and a new angle is there about 0.16 s after it is asked for.

So `wheel()` works backwards: the sideways force the path needs 0.16 s from now, the slide that gives this force, the turn of the nose that gives this slide, the wheel for that turn.

- **The same limit sets the speed.** From a left bend into a right one the nose has to swing across, which takes longer the faster the car goes. `line_speeds()` slows down for it. Without that, ACE went into the walls on Hakone.
- **Bends ahead** come from the arcade's own heading function (`road_phi_ahead()`). The direction stored in the road sections is up to 4° off.

---

## 3. How It Drives

Every race, `ai_reset()` draws for each driver:

| | Range | Effect |
|---|---|---|
| `wild` | by level | Cool (0) to wild (1): how much it goes for other racers (§3.3) |
| `rough` | by level | Smooth (0) to rough (1): how late it sees traffic, how it runs wide in bends, how hard it brakes |
| `pace` | ±1.5 % | Top speed |
| `pref_lane` | -0.82 to 0.82 | Its lane on a free road, different for each seat, so they do not drive in one line |

`wild` and `rough` are the arcade's four-quadrant driving style: contact with rivals on one axis, walls and traffic on the other. `ai_style_name()` names the quadrant for the log.

### 3.1 The Road Ahead

The walls, splits and bends come from the arcade's own course data, through `CSectionManager::GetSectInfo_InterArea` (it goes on into the next area once the route is decided). A section is `0x28` bytes, about 10 m apart:

| Offset | Meaning |
|---|---|
| `+0x00` | odometer (mm) |
| `+0x04`, `+0x08` | position x, z |
| `+0x0c`, `+0x10` | direction to the **right** of the road (not forward) |
| `+0x14`, `+0x18` | left wall, right wall, as `sx` (mm, + = right) |

- **Why it matters:** before a split the road often widens and closes again within 40 m. A driver that knows the walls only beside itself follows the wide part into the barrier. Almost every area has such places.
- **Piers and toll gates** are not in the walls. `SAreaData + 0xb0` points to records of `0x10` bytes (polygon, first odometer, last odometer, 0), up to a null polygon. A polygon has up to 8 corners (x, z) and their number at `+0x40`. There are 26 in the whole game, in 7 areas. The Ginza bridge is the place to test.
- **Not walls:** the tables at `SAreaData + 0x48` and `+0x50` are the painted zebra. Cars drive over it.
- The zero of `sx` moves less than 0.6 m from an area to the next, so one coordinate holds across a junction.

### 3.2 The Path

`plan_path()` looks at the road again every 3 to 15 frames, by level. It lays a grid over the road ahead (14 rows, 65 columns of 0.6 m) and finds the cheapest way through it by dynamic programming. What costs:

- **Walls and piers:** more than any car, so a car is hit rather than a wall. Checked one step early and one late, with a soft comfort margin on top.
- **Traffic** where it will be when the driver gets there, from 0.7 s before contact.
- **Other racers** the same way, at about a third of the price.
- **Going across faster than the car can**, and leaving the wanted lane or the last path.

`line()` then draws the least bent line on that way's side of every car and wall, and `line_speeds()` gives its speed in every bend, with the real braking distance. When there is no way past a traffic car, the driver follows it about 5 m behind.

**Splits:** the arcade sends everybody to the leader's side. A leading CPU chooses one, the others go to the leader's side (a human leader's too) as soon as the vote starts.

### 3.3 Other Racers

`tactics()` only moves the lane a driver would like. Walls, splits and traffic come first, in the path.

| | What happens | Who |
|---|---|---|
| **Attack** | A racer ahead within reach (12 to 44 m) counts as slower than it is, so the path pulls out on the better side and stays there. Covered: the other side once, then a pause | All. A wild one from further back and for longer; the second side from HARD on |
| **No way past** | Lifts and stays 2 to 3 m behind, or stays on the gas and rams | Cool / wild |
| **Side by side** | Keeps its lane, or leans on the other, sooner when a wall or a traffic car is there to squeeze it into | `wild` under 0.5 / over |
| **Defence** | Keeps its line; covers the side once; goes on mirroring the racer behind and takes the inside before a bend | `wild` under 0.35 / up to 0.65 / over |

### 3.4 Pushing and Getting Off a Wall

- **Pushing a traffic car:** decided by contact with its bumper, at any speed. After 0.2 to 0.6 s the driver falls back, a gap opens, and the path goes round.
- **Stuck:** no progress along the road. The driver backs off the wall or goes round the pier, and keeps to the side it chose until it is past.

### 3.5 The Levels

Every level sees walls, splits and bends in full. The pace is set against the recorded ghosts of real players that come with 3DX+ (`ghosts.bin`).

| | EASY | NORMAL | HARD | EXPERT | ACE |
|---|---|---|---|---|---|
| Pace, against the middle ghost | 83 % | 89 % | 94 % | 98 % | 104 % |
| Average on C1, all 4 starts (km/h) | 225 | 241 | 252 | 265 | 276 |
| `wild` (cool 0, wild 1) | 0 to 0.35 | 0.15 to 0.5 | 0.35 to 0.75 | 0.5 to 0.9 | 0.7 to 1 |
| `rough` (smooth 0, rough 1) | 0.6 to 1 | 0.4 to 0.8 | 0.25 to 0.6 | 0.1 to 0.4 | 0 to 0.2 |
| Notices traffic ahead | 0.75 s | 1.2 s | 2.1 s | 2.6 s | 3.0 s |
| Misjudges a car's place by up to | 1.8 m | 1.3 m | 0.8 m | 0.35 m | 0 |
| Looks again every (frames) | 15 | 11 | 8 | 5 | 3 |
| Backs off a traffic car after | 0.6 s | 0.5 s | 0.4 s | 0.3 s | 0.2 s |

The best tenth of the ghosts is at 103 %; on C1 the middle ghost drives 269 km/h, the best tenth 275. The table is `PROFILES` in [`src/ai.c`](../../src/ai.c): top speed and `side_g` (how hard it goes round bends) set the pace.

**RANDOM** (`AI_RANDOM`, `ai_level()`): one of the five, drawn at the start and again for NEW RACE. RESTART keeps it. No screen shows it.

---

## 4. Cars and Tuning

`ai_pick_car()` in [`src/ai.c`](../../src/ai.c) picks random **standard** cars only (no `CARDB_HIDDEN` ones, no car twice) and tunes each to the power the fastest fully tuned **3DX+ ghosts** drive on that start. `tools/ghostpace.py` prints those tunes; the table is `IDEAL_PW`. Two values: one of them, at random.

| Start (`MT3DX_BENCH_RAMP`) | Power (HP) |
|---|---|
| **C1** `0`, `1` / `2` / `3` | 720 or 740 / 740 or 780 / 720 |
| **New Belt Line** Ariake `4` / Kiba `5` | 740 / 820 |
| **Wangan** `6` to `9` | 820 |
| **Yokohane** `10` / `11` / `12` / `13` | 740 or 780 / 780 or 800 / 800 or 820 / 780 or 800 |
| **Osaka** `14` | 760 or 800 |
| **Hakone** up `15`, down `16` | 760 |
| **Nagoya** `17` | 780 or 800 |
| **Fukuoka** `18` / `19` / `20` / `21` | 740 or 760 / 760 / 720 or 760 / 800 |

The power steps: `14` = 680 HP, `15` 700, `16` 720, `17` 740, `18` 760, `19` 780, `20` 800, `21` 810, `22` 815, `23` 820, `24` 825 (the maximum).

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
  - `RIVAL 1 LEVEL` to `RIVAL 3 LEVEL`, one row for each: `EASY` to `ACE`, or `RANDOM`
  - `VERSUS BOOST`: `OFF` / `ARCADE`
  - `DISTANCE`: `3..50 km`
  - `TIME`: `MORNING` / `NIGHT` / `RANDOM`
- Runs full-screen using the player's saved garage car (aero, wheels, tune, custom meter) and the native arcade Versus HUD (`hud_set_vs`), powered by the exact same `SIM_SLOTS[0..n-1]` loopback link as Local Multi (`G.local_npc_mode = 1`, `G.local_full_1p = 1`).
- `RESTART` races the same rivals again. `NEW RACE` draws new cars, and new levels for `RANDOM`.
- The Free Cam can follow any of the cars ([`CAMERA_MODES.md`](CAMERA_MODES.md) §6).

---

## 6. Porting Checklist for Other Super3DX+ Forks

1. **Physics Bridge (`src/car.h`, `src/car.c`):**
   - Port `car_road_info`, `car_ai_obs`, `car_read_road()`, `car_read_traffic_road()`, `car_set_ai_pilot()`, and the `if (P.ai_on && P.m)` block in `car_update()`. The steering itself is in `src/ai.c`.
   - Two arcade functions are looked up by name, so any game build works: `SLIT_PHIAHEAD` and `SLIT_SECTINFO` in `tools/recomp/mkrcfn.py` (it writes `src/phys/rc_fn.h`). Without them the AI sees a straight road with today's walls.
   - Leave the pilot on between frames. Switching it off clears its memory of the last steering.
2. **AI Engine (`src/ai.h`, `src/ai.c`):**
   - Copy `src/ai.h` and `src/ai.c` directly and add `src/ai.c` to `build.py` (and `platform/switch/Makefile` automatically picks up `src/*.c`).
3. **App & Menu Integration (`src/app.c`, `src/menu.h`, `src/menu.c`):**
   - Wire `ai_reset()` in `local_race_start()`, `ai_pick_car()` (passing `G.local_ramp`) in seat setup, and `ai_step()` + `car_set_ai_pilot()` inside `local_race_frame()`.
   - Add `MENU_VS_NPC` to `MENU_VS_SEL` and `MENU_NPC_VS` setup screen.

---

## 7. Tests

**The driver alone**, made-up roads, no game data: a wall that closes, a pier, an S-bend, traffic, every lane blocked, passing and blocking another racer, no way past, two side by side at a wall, `RANDOM`. `SHOW=1` lists the cases.

```bash
gcc -O1 -Isrc test/ai_path_test.c -lm -o /tmp/ai_path_test && /tmp/ai_path_test
```

**A race of four CPUs** (no boost), faster than the clock:

```bash
cp -r output/save /tmp/test_ai_save      # never the real save
SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_AI_LOG=1 MT3DX_LOCAL_TEST=4:cpu_bench MT3DX_BENCH_LEVELS=0,1,2,4 \
  MT3DX_BENCH_RAMP=0 MT3DX_BENCH_SEED=1 MT3DX_BENCH_FAST=60 MT3DX_BENCH_SECS=120 MT3DX_BENCH_KM=20 \
  build/linux/Fura3DXPlus output/data --save /tmp/test_ai_save --size 320x180 2> /tmp/ai.log
grep -E "ai_bench|bad address" /tmp/ai.log | tail -4
.super3dx/venv/bin/python tools/ghostpace.py /tmp/ai.log     # the levels against the ghosts
```

Send the log to a file, not a pipe: into a pipe the game writes nothing and uses `log.txt` in the save folder instead.

- `MT3DX_BENCH_LEVELS`: the four levels, 0 EASY to 4 ACE. `MT3DX_BENCH_RAMP`: the start, 0 to 21 (the table in §4). `MT3DX_BENCH_SEED`: the same drivers again. `MT3DX_BENCH_FAST=n`: `n` steps a picture; the run ends when all are in, or after `MT3DX_BENCH_SECS` of race. `MT3DX_LOCAL_TEST=4:npc_race` does the same with the cars of NPC Versus.
- In the `ai_bench` line: `barrier` hits on a wall, `hits` on traffic, `rivals` on another racer, `push` the longest / the whole time against a traffic car's bumper, `esc` times it had to free itself, `rank`; `pass` overtakes, `block` defences, `lean` and `touch` contact with racers, `rbrake` seconds on the brake behind one (always 0), `rough` and `wild` the style drawn.

**Results** (2026-12-25), all 22 starts, two line-ups, 120 s each:

| | EASY | NORMAL | HARD | EXPERT | ACE |
|---|---|---|---|---|---|
| Pace, against the middle ghost | 82.8 % | 88.8 % | 94.4 % | 98.2 % | 103.8 % |
| Wall hits per 10 km | 1.6 | 0.7 | 0.1 | 0.2 | 0.85 |
| Traffic hits per 10 km | 2.0 | 0.65 | 0.3 | 0.05 | 0.05 |

- ACE touches walls more than HARD because it drives at the limit. The ghosts of real players lose speed suddenly 2 to 5 times per 10 km on city courses.
- ACE is above the best ghosts on one Wangan start (`6`: 318 against 304 km/h) and a little below them on `2` and `9`.
- In a race of four ACEs: about 9 blocks, 9 leans and 1 overtake in two minutes.
- Nobody stood still, the longest push of a traffic car was 1.6 s, nobody braked behind another racer.
- In NPC Versus, whose lower levels have weaker cars, the pace is 0 to 7 % lower (4 starts).
- Cost on a PC: about 10 to 17 µs per CPU and step. Not measured on a Switch.

---

## 8. Reference Files in Fura3DXPlus

| File | Role |
|---|---|
| [`src/ai.h`](../../src/ai.h), [`src/ai.c`](../../src/ai.c) | Path search, steering, tactics, styles, levels (`PROFILES`), power per start (`IDEAL_PW`), `ai_pick_car()` |
| [`src/car.h`](../../src/car.h), [`src/car.c`](../../src/car.c) | `car_read_road()`, `car_read_traffic_road()`, `car_set_ai_pilot()` |
| [`src/app.c`](../../src/app.c) | `NPC VERSUS` launch, `ai_step()` loop, `MT3DX_AI_LOG` & `MT3DX_BENCH_RAMP` benchmark hooks |
| [`src/menu.h`](../../src/menu.h), [`src/menu.c`](../../src/menu.c) | `MENU_VS_NPC` disc & `MENU_NPC_VS` setup screen |
| [`test/ai_path_test.c`](../../test/ai_path_test.c) | The driver's test, without game data |
| [`tools/ghostpace.py`](../../tools/ghostpace.py) | Pace, bend speeds and tunes of the 3DX+ ghosts, and the levels against them |
| [`tools/pack_fura_discs.py`](../../tools/pack_fura_discs.py) | Baked `NPC versus` arcade disc & topbar headline |
