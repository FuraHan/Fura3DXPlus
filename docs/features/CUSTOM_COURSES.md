# DLC Courses: Custom Routes (Tier A) and Scratch-Built Tracks (Tier B) (`v1.3.3`)

**Status:** Tier A and Tier B **Implemented**, verified on Linux (headless). **Not yet tested on Switch and Android** (see the checklist in [`../TESTING.md`](../TESTING.md), section C). Full edition only: Lite has no DLC.

A *course* is a `.F3DLC` pack with `"type": "course"` and `"capabilities": ["course"]`. It is listed under **time attack > course select > `DLC COURSES (n)`** (UP or a tap; TAB is the traffic key there), on a carousel that is the `DLC MAPS` one ([`OPEN_FREEROAM_AND_CUSTOM_MAPS.md`](OPEN_FREEROAM_AND_CUSTOM_MAPS.md)) with a different list. Two kinds exist.

| | Tier A: custom route | Tier B: scratch-built track |
|---|---|---|
| Geometry | the stock city's own road (no 3D data) | `WPK2` visuals + `WCL2` collision, as a custom map |
| Physics | the arcade's, untouched | NATIVE custom-map physics ([`OPEN_FREEROAM_AND_CUSTOM_MAPS.md`](OPEN_FREEROAM_AND_CUSTOM_MAPS.md) §1a) |
| Goal and timing | the arcade's time attack (countdown, goal, result page) | gates, laps and splits (`src/track.c`) |
| Traffic | `TRAFFIC` pill (the pack's default, switchable) | none yet |
| Records | `<save>/dlc_times.txt` (total) | `<save>/dlc_times.txt` (total + best lap) |

Neither kind touches the stock records or the machine ranking.

## Manifest

Tier A (no `wcl`):
```json
{ "id": "c1_sprint", "name": "C1 Sprint", "type": "course", "capabilities": ["course"],
  "city": "tokyo", "area_id": 28, "start_m": 1535, "length_m": 3000, "time_of_day": "day", "traffic": "off" }
```
`area_id` is an `EAreaId` (1..73) that must be in `city` (`car_area_city()`), else the pack is not listed. `start_m` / `length_m` are metres along that area's road; `length_m` must be above 100.

Tier B (`wpk_day`, `wcl` and a `track`):
```json
"track": { "laps": 3, "gates": [ { "pos": [x, y, z], "yaw": 0, "width": 20 }, ... ] }
```
Metres. `yaw` 0 looks along +z, 90 along +x (the travel direction through the gate). Gate 0 is the start / finish line. `laps` 0 is point to point: the last gate is the goal. 2 to 32 gates (`DLC_MAX_GATES`). Gates are passed **in order**; a gate crossed backwards, or out of order, does not count. A gate counts within `width / 2` of its centre and ±6 m of its height.

## Runtime

- `src/dlc.c` parses the pack (`dlc_course_count` / `dlc_course_get`; `dlc_pack.n_gates`, `gates[]`, `track_laps`).
- Menu: `src/menu.c`, `MENU_FREEROAM` with `menu_state.fr_kind` 1 (`freeroam_enter(m, ret, kind)`). Pills: `TRAFFIC` (Tier A) and `TIME: DAY / NIGHT`.
- Launch (`src/app.c`, `fr_launch_req`): Tier A sets `car_set_custom_route()` and starts the arcade time attack on the city's base course (`dlc_tier_a`, armed, then kept over a pause `RESTART`); Tier B loads the map like a DLC map, starts the car 15 m before gate 0 and calls `track_run_begin()`.
- `src/track.c`: `track_begin` / `track_step` / `track_get` / `track_end`. The timer starts when the car first crosses gate 0 (`CROSS THE LINE` until then). Splits are compared with the best lap of the run. Events: gate, lap, finish.
- HUD: the arcade time attack's own boxes, as on a stock course, with `LAP n / N` (or `GATE n / N` point to point) in place of the distance "till goal", the `TOTAL TIME` box, a `LAP TIME` row per lap in place of the `SECTION TIME` rows (the last four; point to point keeps `SECTION TIME` per gate) and the `RECORD TIME` / `YOUR RECORD` boxes with the pack's own best (`hud_set_track`, `hud_set_records` in `src/hud.c`, `app.c` `track_frame()`). Gate / lap toasts reuse the Free Cam's toast. Layout reference: [`ui-reference/`](../../ui-reference/README.md) 47, 48.
- Finish: `track_frame()` makes the race end like a goal (`race.state = CAR_RACE_GOAL`, `over = 1`, the arcade's clock being off), so the stock end flow runs: the `FINISH` banner, the stock result page (`track_result()` fills `menu_result`: the pack's name, its bests, a `SECTION` row per lap, the first seven), then the menus. The leave path calls `freeroam_cleanup()` (sound off, flags cleared).
- Tier A uses its own name and records: the in-race name box over the minimap (`hud_set_ta_name`), `RECORD TIME` / `YOUR RECORD` from `dlc_times.txt` (`app_dlc_best_ms`), and the result page with the pack's name, the pack's best times and no ranking (`menu_result.name`, `rank` 0). The stock C1 records and ranking are not read or written. Layout reference: `ui-reference/` 50, 51.
- Tier A: `car_start` spreads the arcade's CTimeKeeper checkpoints over the route (`route_fix`), else the route's end is only a TIME EXTEND and the race runs on. Tier B: the time limit is off (`car_set_timer_off`), so TIME UP never cuts a long run; after the finish the car drives on in the scene, leave with the pause menu.
- Pause menu `RESTART` on a track puts the car back at the start and clears the timer.

## Packing: `tools/pack_custom_course.py`

```bash
python3 tools/pack_custom_course.py --make-sample out.F3DLC                 # an original 2.4 km circuit (procedural art)
python3 tools/pack_custom_course.py road.glb out.F3DLC --track route.json   # Tier B from your own mesh
python3 tools/pack_custom_course.py --tier-a out.F3DLC --id c1_sprint --city tokyo --area 28 --start-m 1535 --length-m 3000
```
It reuses `tools/pack_custom_map.py` for `WPK2` / `WCL2` / minimap. A road mesh's faces looking up are ground, vertical faces are walls (same rules as maps).

A Blender scene exports straight to a Tier B pack with `tools/blender_export_f3course.py` (usage in its header). Check and edit packs with the [DLC Kit](DLC_KIT.md).

## Not in `v1.3.3` (planned)

- Blender course exporter (a curve to the route and the scenery) and per-track sky / fog / lighting.
- Live minimap with the car and the gates; a `.f3road` file (the manifest carries the route instead).
- CPU rivals and traffic on tracks, arcade area injection (`SAreaData` / `CSection`): later (the `v1.5.0` AI reads the arcade's own road data, which tracks do not have).
- Saved splits (only the best total and best lap are kept).

## Verification

`cc -Isrc test/track_test.c src/track.c -lm && ./a.out` (the gate logic); then the checklist section C in [`../TESTING.md`](../TESTING.md). Headless: `MT3DX_GOTO=60 MT3DX_COURSE=<idx>[,<night>]` launches the idx-th course once.
