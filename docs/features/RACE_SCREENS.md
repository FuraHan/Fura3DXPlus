# Screens of a local race: cars coming in, short list, result page

NPC Versus and Local Multi, from 2 to 12 cars (`v1.7.3`). Full edition only (`#ifndef FURA_LITE`). LAN and online versus, Ghost Battle and Lite keep the arcade's screens.

## 1. For the player

**Before the race** every car drives in from the side, turns to you and stops, with a lane in its paint behind it. The words show who drives, the car's logo and its HP.

| Race | Places |
|---|---|
| 2 cars | half of the screen each, `VS` between them |
| 3 to 12 cars | a lane each over the whole width, from the left and from the right in turn. The fewer cars, the larger they are |
| Teams, 2 against 2 | a corner each, a side for each team, in the team's colour |
| Teams, 6 cars or more | two columns in the teams' colours |

**In the race** a short list stands under your place and the distance: the leader and the cars around you, five at most, you in orange. Red metres: that car is ahead of you. In a team battle the teams stand above it with their points or the place of their best car. The boxes at the top stay as they are. A small view or the touch layout may have room for fewer lines.

**After the race,** when every person has seen their place, the result page comes: the winner large on the left with the time, the others under each other with the metres they were behind when the race ended. They have no time, because the race ends for everybody together. Your lane has an orange bar at its end. In a team battle the title says who won, and the teams stand under the winner.

It stays about 5 seconds after everything has come in. OK, `START` or a tap goes to its end first, then on to `Continue?`, which comes up on top of the page.

## 2. How it works

| Part | Where |
|---|---|
| Places of lanes, cars and words; which cars the short list shows | `big_cell()`, `big_result()`, `big_board()` in `src/biglobby.h`: no game code, tested by `test/biglobby_test.c` |
| Cars coming in | `src/vslist.h`, on when `vs.match_lanes` is set: `local_load_cars()` (`src/app.c`) sets it, in its own copy of the menus, so the LAN's never have it |
| Short list | `hud_set_board()`, `draw_board()` (`src/hud.c`). `hud_set_vs()` clears it |
| Result page | `src/vsresult.h` draws, `local_result_open()` and `local_draw_result()` (`src/app.c`) give it the cars by place. It starts `LOCAL_FINISH` frames after the race's end |

**On a screen faster than 60 Hz** the cars coming in are drawn at the screen's own rate, between their 60 steps a second (`vs.match_sub`, `local_load_smooth()`), as a race with `MOTION INTERPOLATION` is; with that option off they keep the 60 steps. Without a loading thread (PC) the course does not load while the cars move; it goes on once they stand. The result page still moves in 60 steps.

- **The same lanes on both screens.** `vsl_car()` and `vsl_lane()` move a car and its lane for the screen before the race and for the result page. On the page they run half as fast again.
- **The metres** are taken in the frame the race ends (`local_left[]`). Afterwards the cars roll on.
- **While the page covers the screen, the race's views are not drawn,** so it costs less than the race.
- **The times** of the page's parts are the `RES_*` numbers at the top of `src/vsresult.h`, in frames at 60 a second.

## 3. Checked

On Linux by script: 2 to 12 cars, teams of 2 to 6, 16:9, 4:3 and 20:9, two and four views, `TABLETOP`, touch, a watched race, skipping, `RESTART`; with the phone's Vulkan layer; and the Switch build in the Citron emulator. The drivers race exactly as before. Then on a Switch, a phone and a Linux PC with the test version ([`TEST_VERSION.md`](../dev/TEST_VERSION.md)), without a fault.
