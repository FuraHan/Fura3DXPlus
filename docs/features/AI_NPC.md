# Tactical AI Racers & NPC Versus — Architecture & Fork Porting Guide

This guide documents **Fura3DXPlus**'s CPU drivers (`src/ai.h`, `src/ai.c`): how they see the road, steer, attack and defend, their levels and styles, their tuning, and the single-player **`NPC VERSUS`** mode. It is written so that you can port them into other **Super3DX+** forks.

---

## 1. Architecture Overview

Each AI driver controls a **real recompiled `CMachine` physics instance** (not a scripted rail spline), with the same tyres, slipstream, weight transfer and collisions as a human player. Every frame (60 Hz):

1. **Sense** (`src/car.c`)
   - `car_read_road()`: where the car is, and the **300 m ahead** in samples of 10 m: left wall, right wall, bend, and what stands between the walls (bridge piers, toll gates). See §3.1.
   - `car_read_traffic_road()`: every traffic car's place, size and real speed. The speed is measured from how far the car came since the last step, because the stored one is wrong while it is being pushed.
   - The rivals' places are added to the same list (`src/app.c`).
   - The car's own speed is **not** `c->speed` alone, see §2.
2. **Decide** (`ai_step()`, `src/ai.c`)
   - The lane it would like: its own on a free road, the leader's side at a split, or the one its attack or defence asks for (§3.3).
   - The **path**: the cheapest way through the road ahead that stays near that lane (§3.2).
   - The speed: the lowest of what the bends allow, what the path allows, and a traffic car in front when there is no way past. Another racer never makes it brake.
3. **Steer** (`wheel()`, `src/ai.c`): the wheel angle the path needs (§2). `car_set_ai_pilot()` in `src/car.c` hands it to the arcade car.

Used by NPC Versus, the CPU seats of Local Multi, the Free Cam's `AUTO: CPU` and the AI driver of LAN versus. Story, Ghost Battle and 10 outrun keep the arcade's own rivals. Lite has no AI. In LAN versus only the other cars' places in the world are known: `car_road_find()` turns them into places on the road (within a few centimetres, at any distance).

---

## 2. How It Steers

**Do not use the arcade's own pilot** (`yt::CMcPilot::Drive`) at race speed: at 280 to 325 km/h it swerves left and right, because it reacts late and a spring inside it pushes away from walls that are still 2 m off.

The car was measured instead, on itself and on the arcade's ghosts. `src/ai.c` has the numbers under "how the car goes round":

- A car goes round a bend as hard as it **slides**, the angle between where it points and where it goes. `SLIDE_F` / `SLIDE_A` is that curve, up to 46 m/s² at 38°.
- The nose turns with the wheel, at most `min(1.67, 65 / speed)` rad/s, and a new angle is there about 0.16 s after it is asked for.

So `wheel()` works backwards: the sideways force the path needs 0.16 s from now, the slide that gives this force, the turn of the nose that gives this slide, the wheel for that turn.

- **The same limit sets the speed.** From a left bend into a right one the nose has to swing across, which takes longer the faster the car goes. `line_speeds()` slows down for it. Without that, ACE went into the walls on Hakone.
- **The arcade's speed is the speed along the nose.** In a slide the car really goes up to a sixth faster: `hypotf(c->speed, c->phys.lat)`. That is the speed `ai_step()` uses, for the rivals too. With `c->speed` alone a driver comes out of a hard bend with up to 30 % less side force than it needs, and most of them hit the same wall.
- **Bends ahead** come from the arcade's own heading function (`road_phi_ahead()`). The direction stored in the road sections is up to 4° off.

---

## 3. How It Drives

Every race, `ai_reset()` draws for each driver:

| | Range | Effect |
|---|---|---|
| `wild` | by level | Cool (0) to wild (1): how much it goes for other racers (§3.3) |
| `rough` | by level | Smooth (0) to rough (1): how late it sees traffic, how lazily it holds its line, how it runs wide in bends, how hard it brakes |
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
- **A wall juts out at a section, not between two.** `read_road_ahead()` therefore takes the nearer section's own wall as well as the value in between. Without it a driver sees such a corner from some places only.
- **Piers and toll gates** are not in the walls. `SAreaData + 0xb0` points to records of `0x10` bytes (polygon, first odometer, last odometer, 0), up to a null polygon. A polygon has up to 8 corners (x, z) and their number at `+0x40`. There are 26 in the whole game, in 7 areas. The Ginza bridge is the place to test. Each keeps its own number (`isl_lo[n]`, 8 at a time) over the whole 300 m: a driver looks at 60 m of one number at once, and two gate posts under the same number would close the gate between them. That was why every level lost 60 to 80 km/h at a toll up to `v1.8.0`; now HARD and above go through flat out.
- **Before a split is decided** the course can only be read to the end of the area. The direction asked for past it comes back as 0, which looks like a hairpin: `read_road_ahead()` takes the road as straight from there on.
- **Not walls:** the tables at `SAreaData + 0x48` and `+0x50` are the painted zebra. Cars drive over it.
- The zero of `sx` moves less than 0.6 m from an area to the next, so one coordinate holds across a junction.

### 3.2 The Path

`plan_path()` looks at the road again every 3 to 15 frames, by level. It lays a grid over the road ahead (14 rows, 65 columns of 0.6 m) and finds the cheapest way through it by dynamic programming. What costs:

- **Walls and piers:** more than any car, so a car is hit rather than a wall. Checked one step early and one late, with a soft comfort margin on top. In a slide the tail needs more room, and keeps it until the nose is round again (`tail[]`).
- **Traffic** where it will be when the driver gets there, from 0.7 s before contact. The driver counts with the speed it will have by then: just after a crash it soon goes faster than now, and a gap that looks too short is not.
- **Other racers** the same way, at about a third of the price.
- **Going across faster than the car can**, and leaving the wanted lane or the last path.

`line()` then draws the least bent line on that way's side of every car and wall, and `line_speeds()` gives its speed in every bend, with the real braking distance. When there is no way past a traffic car, the driver follows it about 5 m behind.

**Splits:** the arcade sends everybody to the leader's side. A leading CPU chooses one, the others go to the leader's side (a human leader's too) as soon as the vote starts. The side only changes once the leader is 1.5 m past the middle, so a leader that weaves does not make the others swing.

### 3.3 Other Racers

`tactics()` only moves the lane a driver would like. Walls, splits and traffic come first, in the path.

| | What happens | Who |
|---|---|---|
| **Attack** | A racer ahead within reach (24 to 44 m) counts as slower than it is, so the path pulls out on the better side and stays there. Covered: the other side once, then a pause | All. A wild one from further back and for longer; the second side from HARD on |
| **No way past** | Stays on the gas and pushes; only the coolest come off it right at the bumper | All / `wild` under 0.25 |
| **Side by side** | Keeps its lane, or leans on the other, sooner when a wall or a traffic car is there to squeeze it into | `wild` under 0.5 / over |
| **Defence** | Keeps its line; covers the side once; goes on mirroring the racer behind and takes the inside before a bend | `wild` under 0.35 / up to 0.65 / over |

In a team battle all this is only for cars of other teams. What drivers do for a teammate: [`TEAM_BATTLE.md`](TEAM_BATTLE.md) §2.

### 3.4 Pushing and Getting Off a Wall

- **Pushing a traffic car:** decided by contact with its bumper, at any speed. After 0.2 to 0.6 s the driver falls back, a gap opens, and the path goes round. Alongside of a car is not behind it: the driver goes on past.
- **Misjudging a car's place** counts only while closing in fast. Next to a car that is as slow, nobody misjudges it. Nobody is ever wrong by more than a lane (`LANE`).
- **Toll gates:** while there are gates in the 300 m ahead, every level notices traffic 3 s before it gets there. On an open road a late look leaves room to swerve, between two gate posts it does not.
- **Behind a stopped car** nobody waits: below 18 km/h, and while getting off a wall, the rule that keeps teammates and calm drivers off a bumper does not count.
- **Stuck:** no progress along the road. The driver backs off the wall or goes round the pier, and keeps to the side it chose until it is past.

### 3.5 The Levels

**Everybody drives flat out.** Every level keeps the pedal down about 95 % of the time, and brakes only where ACE does: tight bends, no way past a traffic car, getting off a wall. There is no top speed per level. What sets the levels apart is the car (§4) and the mistakes.

| | EASY | NORMAL | HARD | EXPERT | ACE |
|---|---|---|---|---|---|
| Side force it can hold in a bend (m/s²) | 33 | 36 | 39 | 41 | 42.6 |
| Side force it goes in with | 34 | 38 | 38 | 38 | 38 |
| Goes into a bend too fast by (`blunder`, times `rough`²) | 4.5 | 3 | 2 | 2 | 3 |
| `wild` (cool 0, wild 1) | 0 to 0.35 | 0.15 to 0.5 | 0.35 to 0.75 | 0.5 to 0.9 | 0.7 to 1 |
| `rough` (smooth 0, rough 1) | 0.6 to 1 | 0.4 to 0.8 | 0.25 to 0.6 | 0.1 to 0.4 | 0 to 0.2 |
| Notices traffic ahead | 0.75 s | 1.2 s | 2.1 s | 2.6 s | 3.0 s |
| Misjudges a car's place by up to | 1.8 m | 1.8 m | 1.8 m | 1.4 m | 0 |
| Looks again every (frames) | 15 | 11 | 8 | 5 | 3 |
| Backs off a traffic car after | 0.6 s | 0.5 s | 0.4 s | 0.3 s | 0.2 s |

The table is `PROFILES` in [`src/ai.c`](../../src/ai.c).

**Making a level weaker or stronger:** change `misjudge_mm`, or its tune (`UNDER` in `ai_pick_car()`). Measured on HARD over all 22 starts:

| Change | Pace |
|---|---|
| `misjudge_mm` 800 to 1300 / 1700 | -0.7 % / -1.3 % |
| `hands` 39 to 33, or `blunder` 2 to 6 | -0.1 %, but twice the wall hits |
| `rough` + 0.35, a four times lazier line, or half as many looks at the road | none |
| One tune point less | about -0.5 % |

So only traffic costs real time: one more hit in 10 km is 0.8 %. The other numbers are what a driver looks like. Do not lower `side_g` or `brake_g` much: the driver then lifts and brakes where nobody would, and it feels like cruising.

### 3.6 VERSUS BOOST

- **`ARCADE`** is the arcade's own help for the car behind (`car_set_go_all_out(0)`), for humans in split-screen too. On top of it, a CPU below ACE makes fewer mistakes when it is far behind the player (none from 80 m on, and it sees traffic up to three times earlier) and more when it is far ahead (up to five times as many from 120 m on). It never lifts for this. The number is `slack`; the app sets `behind_m` before each step.
- **`OFF`** switches both off.

**RANDOM** (`AI_RANDOM`, `ai_level()`): one of the five, drawn at the start and again for NEW RACE. RESTART keeps it. No screen shows it.

---

## 4. Cars and Tuning

With `CPU CARS` / `RIVAL CARS: CHOOSE` you choose the cars ([`LOCAL_MULTIPLAYER.md`](LOCAL_MULTIPLAYER.md) §3), Special Vehicles included, and only the tune below is the game's.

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

### How Much Tuning

34 points are a full tune. In NPC Versus the lower levels are tuned after **your** car, so a young garage car gets rivals it can race. The tune is set when you leave the tuning page, and RESTART keeps it.

| Level | NPC Versus | Local Multi | Power off the course's best |
|---|---|---|---|
| **EASY** | yours - 8 | 28 to 31 | up to 5 steps, either way |
| **NORMAL** | yours - 3 | 29 to 33 | up to 3 |
| **HARD** | same as yours | 31 to 34 | up to 2 |
| **EXPERT** | 34 | 33 or 34 | up to 1 |
| **ACE** | 34 | 34 | 0 |

- NPC Versus halves the last column, and scales the course's best power down with the points.
- Local Multi has at least 14 power (`680 HP`, as the arcade's full tune).
- With a stock car, EASY, NORMAL and HARD are all near stock. Only their mistakes set them apart.

---

## 5. Single-Player `NPC VERSUS` Mode

- The **first disc** of `Versus battle` (`MENU_VS_SEL`), left of `LAN versus`, `Server browser` and `Direct connect`: choose a car, then `VERSUS BATTLE`. BACK, also after a race, returns to this disc. The picture is made by [`tools/pack_fura_discs.py`](../../tools/pack_fura_discs.py) and built into the program. From `v1.3.4` to `v1.7.0` the mode was a row of Local Multi.
- Opens `MENU_NPC_VS` (`draw_optlist`) to choose:
  - `RIVALS`: 1 to 11 CPU opponents (Lite: 1 to 3). More than 3: [`BIG_LOBBY.md`](BIG_LOBBY.md)
  - `RIVAL 1 LEVEL` to `RIVAL 3 LEVEL`, one row for each: `EASY` to `ACE`, or `RANDOM`
  - `COURSE`: `CHOOSE` (the area cards) or `RANDOM`. Either way the start rolls past before the tuning
  - `RIVAL CARS`: `RANDOM`, or `CHOOSE`: maker, car and colour for `RIVAL 1`, then the next. BACK opens the one before, on the first rival it returns to this page
  - `TEAMS`, `START ORDER` and `RIVAL PARTS`: [`TEAM_BATTLE.md`](TEAM_BATTLE.md) §1
  - `VERSUS BOOST`: `OFF` / `ARCADE` (§3.6)
  - `DISTANCE`: `3..50 km`
  - `TIME`: `MORNING` / `NIGHT` / `RANDOM`
- Runs full-screen using the player's saved garage car (aero, wheels, tune, custom meter) and the native arcade Versus HUD (`hud_set_vs`), powered by the exact same `SIM_SLOTS[0..n-1]` loopback link as Local Multi (`G.local_npc_mode = 1`, `G.local_full_1p = 1`).
- Before the race the course's page and the cars coming in cover the loading ([`BIG_LOBBY.md`](BIG_LOBBY.md) §2).
- `RESTART` races the same rivals again, in a new start order with `START ORDER: RANDOM`. `NEW RACE` draws new cars (or asks for them again with `CHOOSE`), and new levels for `RANDOM`.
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

**The driver alone**, made-up roads, no game data: flat out on a straight and in a fast bend, a wall that closes, a pier, an S-bend, traffic, every lane blocked, passing and blocking another racer, no way past, two side by side at a wall, a toll alone, with traffic and with a split, a leader that weaves, a stopped car ahead, the tunes, `RANDOM`. `SHOW=1` lists the cases.

```bash
gcc -O1 -Isrc test/ai_path_test.c -lm -o /tmp/ai_path_test && /tmp/ai_path_test
```

**A race of four CPUs** (no boost unless `MT3DX_BENCH_BOOST=1`), faster than the clock:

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
- `MT3DX_BENCH_ME=<level>[:<tune>]` with `4:npc_race` and `MT3DX_BENCH_LEVELS`: a CPU in your seat, with that many points of tuning. It shows how far the levels finish from "you".
- In the `ai_bench` line: `barrier` hits on a wall, `hits` on traffic, `rivals` on another racer, `push` the longest / the whole time against a traffic car's bumper, `esc` times it had to free itself, `rank`; `pass` overtakes, `block` defences, `lean` and `touch` contact with racers, `rbrake` seconds on the brake behind one (always 0), `rough` and `wild` the style drawn, `gas` the share of the race at full throttle (%), `tune` power + handling.

**Results** (2027-01-01, `v1.8.1`). Four CPUs with the tunes of Local Multi, all 22 starts, 120 s each, boost off, 22 to 44 drives a level:

| | EASY | NORMAL | HARD | EXPERT | ACE |
|---|---|---|---|---|---|
| Pace, against the middle ghost | 96 % | 99 % | 100 % | 101 % | 102.5 % |
| At full throttle | 95 % | 95 % | 95 % | 95 % | 95 % |
| Wall hits per 10 km | 2.9 | 1.4 | 0.5 | 0.4 | 0.3 |
| Traffic hits per 10 km | 3.1 | 1.5 | 1.9 | 0.9 | 0.3 |

NPC Versus (measured 2026-12-25 on `v1.5.0`), 5 km, with an ACE-level CPU in the player's seat (a very good player): metres behind it at the end, and races lost to it out of 16.

| Player's tune, boost | EASY | NORMAL | HARD | EXPERT | ACE |
|---|---|---|---|---|---|
| 34, `ARCADE` | 116 (16) | 59 (14) | 69 (14) | 35 (12) | -12 (9) |
| 34, `OFF` | 485 (16) | 259 (16) | 174 (15) | 109 (11) | 39 (11) |
| 20, `ARCADE` | 62 (16) | 32 (15) | 22 (13) | | |
| 8, `ARCADE` | 50 (16) | 21 (15) | 17 (13) | | |

- **Against a beginner** (an EASY-level CPU in the player's seat, full tune, `ARCADE`): EASY finishes level with it and wins 6 of 16. NORMAL is 100 m ahead, HARD 128 m.
- **They stay in sight** (20 km races with `ARCADE`, full tune, `v1.8.1`): with a HARD-level CPU in the player's seat the nearest rival was within 100 m 99 % of the time, each of the three within 150 m 76 to 93 %. With an EASY-level one in it, 74 % and 67 to 68 %: NORMAL is 62 m ahead on average, HARD 101 m, EXPERT 121 m.
- **Fewer mistakes for EXPERT far ahead were tried** (#8) and dropped: with at most three times its mistakes instead of five it was 218 m ahead of a weak player instead of 121 m.
- One race says little: a single traffic hit costs about 100 m. Compare 16 or more.
- With `ARCADE`, the levels finish close together. `OFF` shows the difference.
- On Hakone everybody is at full throttle less (77 to 85 %).
- Nobody stood still or crawled (no car under 40 km/h at any 5 s mark); the longest push of a traffic car was 1.7 s.
- Cost on a PC: about 10 to 17 µs per CPU and step, and 8 µs for the road it reads. Each seat looks at the road in another step: with 12 CPUs no step takes more than 0.2 ms, before it was up to 0.6 ms. Not measured on a Switch.

**Running many races at once:** each needs about 400 MB of graphics memory, up to 700 MB while it loads. On a 4 GB card start no more than nine; with more, some crash in the driver at their start.
---

## 8. Reference Files in Fura3DXPlus

| File | Role |
|---|---|
| [`src/ai.h`](../../src/ai.h), [`src/ai.c`](../../src/ai.c) | Path search, steering, tactics, styles, levels (`PROFILES`), power per start (`IDEAL_PW`), `ai_pick_car()` |
| [`src/car.h`](../../src/car.h), [`src/car.c`](../../src/car.c) | `car_read_road()`, `car_read_traffic_road()`, `car_set_ai_pilot()` |
| [`src/app.c`](../../src/app.c) | `NPC VERSUS` launch, `ai_step()` loop, `npc_tunes()`, `MT3DX_AI_LOG` & `MT3DX_BENCH_*` benchmark hooks |
| [`src/menu.h`](../../src/menu.h), [`src/menu.c`](../../src/menu.c) | `MENU_VS_NPC` disc & `MENU_NPC_VS` setup screen |
| [`test/ai_path_test.c`](../../test/ai_path_test.c) | The driver's test, without game data |
| [`tools/ghostpace.py`](../../tools/ghostpace.py) | Pace, bend speeds and tunes of the 3DX+ ghosts, and the levels against them |
| [`tools/pack_fura_discs.py`](../../tools/pack_fura_discs.py) | Baked `NPC versus` arcade disc & topbar headline |
