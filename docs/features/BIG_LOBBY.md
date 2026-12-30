# Big races: up to 12 cars

The arcade links four cabinets, so a versus race has four cars at most. The Full edition races up to **12 cars** in NPC Versus and Local Multi (at most 4 humans, CPUs in the rest). LAN and online rooms still hold 4: that part comes in a later `v1.7.x`. Lite stays at 4.

A race of 2 to 4 cars does not use any of this. It drives exactly as before.

## 1. For the player

| Where | What |
|---|---|
| NPC Versus | `RIVALS`: 1 to 11 |
| Local Multi | `CARS`: 2 to 12, `HUMAN PLAYERS`: 0 to 4 |
| Views | With more than 4 cars only humans get a view. With 0 humans, `VIEW MODE` shows the first four cars or `SPECTATE` |
| Levels | Up to 3 CPUs have a row each. From 4 on: `LOWEST CPU LEVEL` and `HIGHEST CPU LEVEL`, and each CPU draws one between them. `RESTART` keeps the levels, `NEW RACE` draws again |
| CPU cars: `CHOOSE` | You pick every one, one after another (`CPU 7 / 11`) |
| `RANDOM` on the brand select, far right | The game picks that car: a standard one that nobody else has. The next CPU starts on `RANDOM` too, so the rest takes one press each. It is there for humans as well, and in races of up to 4 cars |
| The three boxes at the top | The leader, the car ahead of you and the car behind you. The word under the distance says which: `1ST`, `AHEAD`, `BEHIND`. If you lead or are last, one box shows another car, with its place (`3RD`) |
| Before the race | The course's page, then all cars on one screen, each driving in as on the arcade's VS screen. A lane in the car's paint follows it and shows who drives, the car's logo and its HP. A lane each over the whole width, from the left and the right in turn ([`RACE_SCREENS.md`](RACE_SCREENS.md)). About 3.5 s with 12 cars; OK, `START` or a tap skips it |
| Teams, start order, parts | [`TEAM_BATTLE.md`](TEAM_BATTLE.md) |
| Free Cam, `SPECTATE` | `CAR` goes through all 12. `AUTO FOCUS` in SETTINGS changes the car by itself ([`CAMERA_MODES.md`](CAMERA_MODES.md) §6) |

The race ends for everybody when the first car passes the goal, as in the arcade. There is no replay of a race with more than 4 cars, and no big race on a DLC map.

## 2. How it works

Each car has its own copy of the arcade's physics in memory, as split screen always had ([`LOCAL_MULTIPLAYER.md`](LOCAL_MULTIPLAYER.md) §1). `src/carbig.h` (a part of `car.c`) teaches each copy to know 11 others in place of 3.

- **The other cars.** The first three are the arcade's own `yt::CLxRival` objects. Each further one is a copy more of that class, set up with its own car's data. `tools/recomp/mkrcfn.py` lists the functions we step into (`BIG`, `BIG_OVERRIDDEN`), so they collide, are drawn and pull each other along at the same moments as the arcade's three.
- **Junctions.** The first car over the line chooses the way with its side of the road, once for all cars (`big_branch()`).
- **The finish and the places** come from all the odometers.
- **The start** has rows of four cars, 15 m apart. Who stands where: `START ORDER` ([`TEAM_BATTLE.md`](TEAM_BATTLE.md)). The goal is the same for all.
- **Traffic.** Each copy runs its own traffic, and it has to be the same in all of them.
  - The arcade lets traffic cars come and go around four cars. `big_traffic()` chooses these four places once for all copies. From then on every copy has the same cars, to the bit.
  - A traffic car that is hit moves a little differently in each copy. After every step, `car_traffic_share()` takes that car from the copy of the racer nearest to it and gives it to the others.
  - The arcade has room for 12 traffic cars. Around 1 to 9 are on the road at a time, about as many as in a race of 4.
  - The four places reach about 1.2 km. If the field is longer than that, the last cars drive on an empty road.

**The pages before the race** (`G.local_phase == 6`). `local_load_open()` opens them after the tuning, `local_load_frame()` runs them. First the arcade's course page (`draw_vs_loading()`) until the cars are loaded, then the cars coming in (`MENU_VS_MATCH`).

- In Lite: the arcade's own screen.
- In Full: the lanes of `src/vslist.h`, as the arcade has places for four. `big_cell()` (`src/biglobby.h`) says where each row, car and text goes. The small cars are drawn as the garage's.
  - The cars move as in the arcade's own animation (`BATTLE[]`, `src/battle.h`). Only the way in is longer, so that they start outside a wide screen too.
  - `vsl_lane()` takes the end of the lane from the car's place in that frame, so the lane is always behind the car. It slides on under the car while that one turns and stops. The words come when the lane has passed them.
  - The lane's colour is the car's paint chip, made darker for the white words (at least 4.5:1).
- The course loads meanwhile. If it is not ready at the end, the list stays, with `NOW LOADING`. Then the race starts.

`local_n` (`src/app.c`) is the number of cars in the race. `local_views()` is the number of views on the screen (1 to 4). `car_unseen()` leaves out what is only for drawing in the copies of cars without a view.

## 3. What it costs

Measured on a desktop PC: one step of all cars takes 0.88 ms with 12 cars, 0.43 ms with 4. Memory: about 95 MB more with 12 cars, and no more after five races in a row. Between the tuning and the race the picture stood still for about 0.85 s; now the longest single frame is 0.03 s, or about 0.2 s the first time a course is opened. On a Switch, handheld, 12 cars run at 60 FPS ([`BENCHMARK.md`](BENCHMARK.md) §5). On a phone the graphics chip is the limit.

## 4. Tests

- `test/biglobby_test.c`: when the two level rows show, and that the lowest never ends up above the highest; the words in the boxes; that no two rows of the list lie over each other; which car `AUTO FOCUS` takes.
- `MT3DX_LOCAL_TEST=12:cpu_bench` with `MT3DX_BENCH_RAMP=0` to `21`: 12 CPUs from each start. On 2026-12-29 all 22 races of 5 km reached the goal, with places 1 to 12 given once each.
- A race of 4 with a fixed `MT3DX_BENCH_SEED` prints the same `ai_bench` lines as `v1.6.2`.
