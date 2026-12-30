# Team battles, start order and random parts

Teams in NPC Versus and Local Multi, with 2 to 6 teams and up to 12 cars. The same setup pages also choose a random start order and random parts for the cars. Full edition only (`#ifndef FURA_LITE`). LAN and online versus have no teams.

With `TEAMS: OFF`, `START ORDER: FIXED` and `STOCK` parts a race drives exactly as before.

## 1. For the player

| Row | Choices | Where |
|---|---|---|
| `TEAMS` | `OFF`, or a number of teams | both pages |
| `TEAM WIN` | `POINTS` or `FIRST CAR` | with teams |
| `PLAYERS` | `TOGETHER` or `APART` | Local Multi, with teams and 2 people or more |
| `START ORDER` | `RANDOM` or `FIXED` | both pages |
| `CAR PARTS` (NPC Versus: `RIVAL PARTS`) | `RANDOM` or `STOCK` | both pages |

The first choice is the one the game starts with. Like the other rows of these pages, they are kept until you close the game.

**Teams have the same size,** 2 cars or more:

| Cars | Teams |
|---|---|
| 4 | 2 |
| 6 | 2, 3 |
| 8 | 2, 4 |
| 9 | 3 |
| 10 | 2, 5 |
| 12 | 2, 3, 4, 6 |

With 2, 3, 5, 7 or 11 cars there is only `OFF`, and the note under the row says why.

- **Colours:** A red, B blue, C yellow, D green, E purple, F white. The letter is always there too, so nobody has to tell the colours apart. The cars keep their own paint.
- **Who is on which team:** in NPC Versus you are on A. In Local Multi, `TOGETHER` puts the people on A and then on B when A is full. `APART` puts each on the next team.
- **`POINTS`:** with 12 cars the first gets 12 points and the last 1. The team with the most points wins. If two have the same, the one whose best car is further ahead wins.
- **`FIRST CAR`:** the team of the winning car wins.
- **`START ORDER: RANDOM`:** anyone may start in front. In a team battle the teams change places, each team stays together, and its cars are mixed inside it. It is drawn again at every start, for `RESTART` too. Up to 4 cars start side by side, so there only the lane changes.
- **Random parts:** body kit, bonnet, wing, mirrors, wheels, sticker and neon, only what that car really has. `RESTART` keeps them, `NEW RACE` draws again. In NPC Versus your own car stays as it is in your garage.

**In the race:**

| Where | What |
|---|---|
| Boxes at the top | `1ST`, `AHEAD` and `BEHIND` are cars of other teams. A fourth box, `TEAM`, has the distance to your nearest teammate. Each has its team's chip. A narrow view (2 players side by side) leaves out `1ST` |
| Under your place | All teams in order, with their points or the place of their best car, over the short list of the race's order ([`RACE_SCREENS.md`](RACE_SCREENS.md)) |
| Over the cars | The names in the team's colour |
| Minimap | Teammates are green arrows, the others pink |
| Free Cam | The line about the car names its team |

Before the race the cars come in with lanes in the team's colour: 2 teams have a side each, 4 teams a corner each. After the race the result page has the winning team in its title and all teams under the winner's car ([`RACE_SCREENS.md`](RACE_SCREENS.md)).

## 2. CPU drivers in a team

`team` in `car_ai_obs` and `ai_slot` (`src/ai.c`). 0 is no team.

- **No attack on a teammate:** `tactics()` attacks, leans on and covers against other teams only.
- **Blocking:** in a team a driver covers its side as one that is 0.2 wilder would, so calm drivers block too.
- **Letting a teammate through:** one that is close behind, faster and in the same lane gets the side with more room. The car in front does not lift.
- **Keeping apart:** in the path (`plan_path()`), touching a teammate costs as much as hitting traffic, and a driver likes 0.9 m beside it (`MATE_ROOM`). Behind a teammate with no way past it comes off the gas early and does not push.
- **`VERSUS BOOST`** measures from the nearest person on another team, so your CPU teammate does not get worse because it is ahead of you.

**Measured** (2026-12-30, Linux, 12 CPUs, the same 6 starts), contacts with teammates in a race:

| | 2 teams | 3 teams |
|---|---|---|
| Drivers that know their team | 23.3 | 16.0 |
| The same drivers without teamwork | 41.7 | 42.7 |

The average speed is about the same (250 against 249 km/h with 2 teams, 250 against 248 with 3).

## 3. How it works

| Part | Where |
|---|---|
| Team sizes, who is on which team, start places, points, boxes, rows of the list, colours | `src/biglobby.h` (`big_teams_ok()`, `big_deal_teams()`, `big_grid()`, `big_team_rank()`, `big_team_boxes()`, `big_team_cell()`): no game code, tested alone |
| Start places in the physics | `car_versus_grid()` (`src/car.c`), called after `car_set_versus()`, which clears it. An online race can never take it over |
| Setup rows | `team_rows()`, `parts_row()`, `order_row()` (`src/menu.c`), kept in `crowd[2]`: 0 Local Multi, 1 NPC Versus |
| Random parts | `menu_random_dress()` (`src/menu.c`) picks, `local_dress_up()` and `local_parts_step()` (`src/app.c`) load one part a frame behind the course's page, `local_draw_car()` and `local_draw_neon()` draw |
| The list before the race | `src/vslist.h`, with teams from 4 cars on |
| HUD | `hud_set_vs_teams()`, `draw_board()`, `team_chip()` (`src/hud.c`). `hud_set_vs()` clears the teams |
| Result page | `src/vsresult.h` |

**What 12 dressed cars cost** against 12 stock ones, in NPC Versus on a desktop PC (two runs each): 0.4 s more loading, a longest single frame of 0.09 s in place of 0.06 s, about 50 MB more memory and 90 MB more graphics memory. After three races in a row with `NEW RACE` it uses no more than after the second.

On a Switch, handheld, the benchmark's race of 12 dressed cars holds 60 FPS. A phone is limited by its graphics chip ([`BENCHMARK.md`](BENCHMARK.md) §5); `CAR PARTS: STOCK` or a lower `RESOLUTION SCALE` helps there.

## 4. Tests

- `test/biglobby_test.c`: every number of cars and teams, each start place given once, teams together at the start, ties, boxes, rows of the list, contrast of the colours.
- `test/ai_path_test.c`: no attack, leaning or covering against a teammate, letting one through, still covering against another team.
- `MT3DX_LOCAL_TEAMS=<n>[:first][:apart]`, `MT3DX_LOCAL_GRID=1` (random start order) and `MT3DX_LOCAL_PARTS=1` (random parts) with `MT3DX_LOCAL_TEST` ([`TESTING.md`](../TESTING.md)). Without them the test races have no teams, the fixed order and stock parts, so older measurements stay comparable. The log names the teams, the start places and each car's parts.
- On 2026-12-30 races of 3 km with 2, 3, 4 and 6 teams ran from all 22 starts: all reached the goal, with places 1 to 12 given once each.
- Without teams, races of 4 and of 12 cars with a fixed `MT3DX_BENCH_SEED` print the same `ai_bench` lines as before teams were added.

## 5. Not built

Teams in LAN and online versus, teams of different sizes, choosing the parts by hand, cars painted in the team's colour.
