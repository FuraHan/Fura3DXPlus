# Open Roam and custom maps (`v1.3.0`)

**Status:** works. The NATIVE physics (§1a) is still experimental: checked on Linux, not on Switch and Android. Full edition only.

## Overview

There are two ways to drive without a race:

1. **Open Roam in the stock cities:** choose `OPEN ROAM` on the game mode select (UP lights it, OK opens it; or a tap), then choose an area. There are no route boards or signs, no goal, no time limit and no reverse limit, so you can turn round and drive the course backwards as far as you like. Traffic can be switched off (§0).
2. **Custom maps:** 3D worlds in `.F3DLC` files or folders under `dlc/`, as small as an arena or many kilometres wide. You drive them with the arcade's own car physics (`CMachine` in `phys_rc.c`).

### 0. Open Roam and Free Drive in the stock cities (checked on Linux)

Both are a versus of this machine alone (`MENU_VS` → `MENU_VS_AREA` → race, `EGameMode` 5 so every junction is free), the goal moved to 999 km ahead (`app.c` `car_goal_ahead`) and the time held at 999. They differ in `menu_state.fr_rules`, which `app.c` turns into `car_set_freeroam_unchained`:

| | **FREE DRIVE** (`fr_rules` 1, DOWN or VIEW, then OK) | **OPEN ROAM** (`fr_rules` 0, UP, then OK) |
|---|---|---|
| Route | the arcade's: junction boards, route signs, the route choice | none: `read_jct_blocks` drops the boards, `jct_state` and `race.sign` are 0 (no sign, no chime) |
| Driving backwards | the arcade's reverse limit holds the car a few tens of metres behind the furthest point it reached (it stops dead, wheels spinning) | no limit: `cmapphys_roam` answers `CSlitAdv::LimitReverse` with "not limited" for the player's machine (+0x7b4 is its slit) |
| Traffic | the versus' (light by the arcade's tables) and the oncoming lane's | the same, or none with the area select's **TRAFFIC: OFF** pill |
| DLC maps | none | the `DLC MAPS` pill (no traffic there yet) |

- **Reverse limit:** `src/cmapphys.c` `cmapphys_roam(machine)` sets `rc_on_override` to a handler that answers only `RCF_SLIT_LIMITREVERSE_ADDR`; `car_start` attaches it for an unchained race (`cmapphys_roam(P.m)`) and every other start, `car_movie_start` and `cmapphys_detach` drop it. A custom map's own handler (§1a) replaces it. The course itself (ground, walls, area streaming, the tracker) stays the arcade's, so a car driven backwards keeps its road; verified on C1 for about 2 km against the course's direction.
- **TRAFFIC pill:** `MENU_VS_AREA` draws it at the course select's TRAFFIC place (`traffic_key()`, next to `DLC MAPS`) when `vs.free && fr_rules == 0` (`roam_traffic_key_on`); VIEW or DOWN lights it, OK or a tap toggles `menu_state.roam_traffic`, saved as `roamtraffic` in the `option` file (default on). `car_set_roam_traffic(0)` makes `car_start` set `COtherGen`'s car count (+0xb8, the slots `COtherGen::Init` made) to 0 right after the race's init: `DriveLife` finds no slot to put a car in and every loop over the cars (sweep, hits, display, engine sounds) runs over none. The oncoming lane's cars (`COnComerManager`, on the other carriageway) are only hidden (`n_oncomer = 0`).
- **Why the traffic is light:** `GetpOtherDisposalConfig` (`f_89943d0`) gives a versus on these stages table `0x943d5a0`; `COtherGen::DriveLife` puts a car on the road only when one of its 403 schedule entries (`COtherGen` +0x64, by distance mod 18 km) crosses the spawn horizon and passes the density test, a lane test and a curve test: a car every km or two at 160 km/h. The same is true of FREE DRIVE and of v1.3.0; the oncoming cars are what is mostly seen.
- **Not reachable from the menus:** `fr_launch_req` with `fr_map` 0..4 (a stock city as a time attack, `MT3DX_FR_MAP=0..4`) is cleared to chained by the race start (`app.c`: `car_set_freeroam_unchained(vs && ...)`); Open Roam is the versus path above.

## Architecture

Custom maps have two physics modes, chosen under **OPTIONS > GAMEPLAY > CUSTOM MAP PHYSICS** (Full edition only; saved as `cmapphys` in the `option` file):

| Mode | What drives the car | Status |
|---|---|---|
| **NATIVE** (default) | The arcade's own `CMachine` is placed on the map; the few course-dependent functions it calls are answered from the `WCL2` mesh (§1a) | **Experimental**, verified on Linux |
| **CLASSIC** | The machine runs on a hidden flat course; its velocity is projected onto the map (§1b) | The v1.3.0 behaviour |

### 1a. NATIVE: the arcade's machine on the map (`src/cmapphys.c`, `tools/recomp/mkrcfn.py`), experimental

`CMachine` is a 2.5D simulation. `CEulerGeo2D` integrates x, z and yaw. Height, pitch and roll come from a ground plane (`CTouch::SetPlain`) fitted to four wheel heights, which the machine asks of its course tracker (`CSlit::GetY_OfNeighbor`). Walls come from `CHit::CourseHit`, which fills an `SHitPushBack` that `CMachine::WallReaction` turns into the bounce, the speed loss, the scrape sound and the sparks. So the course is only reached through a handful of functions. Answer those from the map, and everything else (tyres, engine, gearbox, drift, wall reaction, camera effects, sound, tyre marks, smoke) is the arcade's own code, unchanged.

**Override mechanism (generated code untouched):**
- `tools/recomp/mkrcfn.py` scans `phys_rc.c`'s declarations for the mangled names it needs and writes `src/phys/rc_fn.h` (gitignored, game-derived like `rc_addr.h`): `RCF_<NAME>_ADDR` for each and `RC_OVR_FN(a)`, a constant expression true for the overridden ones. `build.py` (exe / switch / android), `build_apk.py`, `build_switch.py` and `tools/pipeline.py --phys` regenerate it when `phys_rc.c` or the script changes. On the local EXP build all 11 names resolve.
- `src/phys/rc_runtime.h`: when `rc_fn.h` exists, `RC_ENTRY(a)` becomes `if (RC_OVR_FN(a) && rc_on_override && rc_on_override(a)) return;`. For every other function this folds to nothing at compile time, so there is no cost. Without `rc_fn.h` (an older tree) nothing changes.
- `rc_on_override` (a function pointer in `rc_runtime.c`) is set only while a NATIVE drive is attached (`cmapphys_attach` / `cmapphys_detach`). A handler that answers pops the return address itself (`esp += 4`, or `+8` for a hidden-pointer `ret 4`), returns floats on the x87 stack (`fpush`) or ints in `eax`, and returns 1. Handlers are pure C: they never call back into recompiled code.
- `phys_rc.o` is shared by Full and Lite. Lite never sets `rc_on_override`, so nothing changes there (`cmapphys.c` is not built for Lite; its header has inline stubs).

**Overridden functions (all checked against `this == the player's machine`; anything else falls through to the arcade):**

| Function | Answer |
|---|---|
| `CTouch::SetPlain` | not answered: it resets the wheel counter, so the next four `GetY_OfNeighbor` calls are wheels 0..3 |
| `CSlit::GetY_OfNeighbor(CVector2)` | the wheel's ground from the map (see the ground model below), in mm on x87 |
| `CHit::CourseHit(CVector3, CSlit&)` | the car's outline (`CHit +0x94`, (z, x) pairs) against the map's walls; fills `SHitPushBack` (`+0x44` flag, `+0x50` contact, `+0x5c` push, `+0x68` normal, `+0x74` normal × speed-in, `+0x80` speed-in) and moves the outline and its centre (`+0x1a4`) |
| `CMachine::RoadDirect(float)` | 0: no road heading to steer the car towards |
| `CMachine::RoadSidePush()` | a zero vector (`ret 4`) |
| `CSlitAdv::LimitReverse(...)` | false: there is no start line to stop reversing over |
| `CSlit::Consist(CVector2)` | no-op: the course tracker stays where it was |

**Placing the machine (`cmapphys_place`)** does what `CMachine::SetFirstPos` does, with the map's point: yaw matrix `+0xa0c` (and transpose `+0xa4c`, CAngle `+0xa94`; arcade phi = display yaw + π), ground plane `+0x9f0`, position `+0xa98` and previous position `+0xaa4` at the machine's ride height, momenta zeroed. Then it calls `CBody::SetFirst`, `CMachine::SetNextSystem`, `CBody::SetFirst`, `CHit::SetFirstPos` and `CCamEff::SetFirst` through `rc_dispatch` between frames. Spawn, kill plane, water and the reset button all use it.

**Ground model (`wheel_ground`):**
- A wheel takes the highest walkable triangle (normal y ≥ 0.62, about 52°) no more than a **step (35 cm)** above its last height. Kerbs, medians and stair treads are climbed; tile seams are bridged by probing ±6 cm around.
- Each wheel's climb rate is the **slope under it along its travel**, −(nₓvₓ + n_zv_z)/n_y. A step's riser adds nothing, because its tread is flat, so **a kerb or median no longer launches the car**.
- A wheel leaves the ground only when the ground drops away faster than a ballistic fall from that climb rate (3 cm suspension tolerance). Downhills stay planted, while ramp lips and crests still throw the car. In the air it falls at g. A drop-off of a step or less (a kerb's back edge, the next stair down) falls at 3 g, as the spring pushes the wheel down.
- A wheel pushed against ground a little more than a step above it (a ledge, the next stair) **holds its height** instead of falling into the solid to the floor beneath. The walls keep the car off it.
- The step it can climb in one frame grows with the slope's own climb (3.7 du a frame up a 23° ramp at 190 km/h), so fast ramps are not mistaken for a ledge.

**Rigid chassis (`chassis_ground`):** each wheel follows the ground on its own, then it is held to the car.
- *Why:* some imported meshes are incomplete. A test map's jump ramps, 4 m tall, have no real side walls. One wheel could ride up a ramp's side edge to 4.8 m while the other three stayed on the tarmac. The arcade's `CTouch` then got a 65° plane, slowed as if on a cliff, and its body stayed rolled over for seconds after all four wheels were back down. This is what the bug video showed.
- *Wheel layout:* worked out once from the first four wheel positions. The nearest wheel is across the axle, the farthest across the car (`wheel_layout`).
- **Twist:** at most 60 cm off the plane of the other three wheels. Only the wheel farthest from the median moves. A lone high wheel **slips off** (it is asked again, with the ground above the cap out of reach). A lone low wheel **hangs**.
- **Roll:** at most 35° across an axle. **Pitch:** at most 30° along the car. A low wheel hangs. A high wheel is held down only while it is in the air; on the ground it is climbing a ramp.
- Rules only measure a wheel against wheels on the ground, since a wheel in the air holds nothing up.
- **Buried:** a wheel pushed sideways under a ramp's slope climbs onto it, a step per frame on top of the ramp's own climb, at the same climb rate as its partner. Ledges are unaffected: a ledge's face is a wall, so the wheels never get over its top.
- **Flight:** with all four wheels in the air they share one fall speed, and their twist, pitch and roll are pulled within the same limits. Without this, the front wheels (off the lip first) fell ever further below the rear and nosed the car down to −52°.
- Placement looks for each wheel's ground up to 1.5 m above the car, so a reset onto a ramp does not drop the front wheels through it.

**Wall model (`gather_walls` + `course_hit`):**
- Wall triangles, and ground triangles too steep to stand on, are sliced at the height the car can touch (lowest wheel to 2.5 m above the highest).
- A face only counts as a wall if it stands **more than a step above the ground at its foot on the car's side**. That ground is probed 8 cm out from the face, accepting ground up to 1 m above the face's top. So **kerbs and stair risers are not walls**. Faces flush with, or buried under, the floor on the car's side are not walls either: a stair block's back face hidden inside the next block, or a ledge's far edge. A 60 cm ledge or a building is a wall.
- An outline point counts as through a wall only if the line from the car's last centre to it **crosses the wall segment**. So a building's other face, whose line runs on past the corner, never pulls the car's nose round the corner into the building. Wall end-points inside the outline (posts, corners) push out along the nearest outline edge, but only **upright** ends (the triangle edge they lie on is steeper than 45°). Where a face's top slopes into the ground, as a ramp's side does, the car is driving up the slope; that end used to stop a 190 km/h car dead. Up to 4 deepest-first iterations.

**Effects:** the machine is in map coordinates, so tyre marks, smoke, sparks and backfire need no conversion.

**Tested headless on Linux** (sandbox pack, `MT3DX_FR_MAP` + `MT3DX_AUTODRIVE`):

| Test | Result |
|---|---|
| 250 km/h into the end wall | stops |
| 150 km/h into a building at 63° | scrapes along it and round the corner |
| 15 cm kerb and 25 cm median | crossed with no hop |
| 8 × 18 cm stairs up to a 1.44 m platform | climbed, then down the far side |
| 60 cm ledge | blocks |
| 4.5 m jump ramp | about 40 m flight, then lands |
| dirt hill descent | wheels stay planted |
| big imported city test map | drives over terrain and railway tracks, scrapes into an alley |
| big test map jump ramps, 190 km/h along a ramp's side edge (`MT3DX_CMAP_AT=1800,12.9,2541,270`) | was 65° pitch / 34° roll and a stall; now ≤ 10° and on at speed, then climbs the table-top ramp and jumps |
| big test map jump ramps, straight jumps at 110 and 190 km/h | flight attitude held (was nosing down to −52°) |
| LS steep street (spawn 1, 120 km/h, steering) | ≤ 29° (was 65° and sliding back) |

**Not tested:** Switch, Android, and how it feels with a real wheel or pad.

### 1b. CLASSIC: the car's speed carried over to the map (`src/car.c`, `src/collide.c`)

The arcade's physics expects a road made of splines (`CCourse`). In CLASSIC mode the car really drives on an endless, flat, straight road that nobody sees (`car_cmap_*`), and its speed is applied to the car on the map's `WCL2` mesh. Its effects (tyre marks, smoke, speed) are read on the hidden road and moved to the car you see with `B · inverse(orig_B)` (`effect_to_map`).

- **Speed (`src/car.c`):** read from the car's momentum, `MF(P.m + 0xab0u..0xab8u) * (inv_m * 0.001f)`, along its own axes (`orig_B[8..10]` forward, `orig_B[0..2]` right), and kept within `[-10, 120] m/s` forward and `[-50, 50] m/s` sideways. Working it out from positions gave spikes whenever the car was put back to the start of the hidden road.
- **Back to the middle:** `CMachine` is put back when it is over 2000 mm off the line (`|sx| > 2000 mm`), over `0.28 rad` off its direction or over `25000 mm` along it. `P.cmap_recentered` holds the turn for that one frame, so the car's direction does not jump.
- **Ground and walls, in 4 steps a frame:**
  - The car never sinks below the ground (`P.cmap_pos[1] <= gy`). It takes off at the lip of a ramp (`P.cmap_ramp_vy`), and probes at the four wheels (`±7 du`) bridge thin gaps between tiles.
  - Walls are felt from `y0 = y + 5.5 du` to `y1 = y + 16 du`: above a kerb, so the car slides along a wall and does not catch on kerbs.
  - From a standstill, holding the brake backs up slowly (`0 → 15 km/h`).
  - Height, pitch and roll follow the ground smoothly, and the hidden road's camera shake is off (`c->camfx[0..3]`).

### 2. The collision mesh, `WCL2` (`src/collide.h`, `src/collide.c`)

`WCL2` holds the map's triangles in a 2D grid, sorted into ground (`|ny| >= 0.42`) and walls. Linux and Android map the file into memory (`mmap`); Windows and Switch read it (`nxport.h`).

- **Questions it answers:** `col_ground_ex()` looks straight down, and ignores what is above `y_top`, so bridges and overpasses work. `col_wall_push()` pushes a circle out of walls.
- **Surfaces (`COL_SURF_*`):** asphalt, dirt, grass, gravel, curb, concrete and water.
- **Made by itself:** `tools/pack_custom_map.py` sorts the triangles by their slope (`ny >= 0.42` is ground, upright ones are walls). You do not have to mark anything.

### 3. The map's model, `WPK2` (`src/app.c`, `src/render.c`)

- It is drawn as the game's own models are (`wpk_open`, `wpk_upload`, `wpk_draw`). `G.fr_track.two_sided = 1` draws both sides of every face, so none goes missing.
- **Loading:** a page with the map's name, a bar and `BACK` (`map_load_frame()` in `src/app.c`, `map_page_draw()` in `src/menu.c`). The race starts once the whole map is in the graphics memory (#30). Until `v1.8.0` it filled in while you were already driving, and the first seconds were an empty world. `BACK` leads to the map select. A map that cannot be opened says `THIS MAP CANNOT BE LOADED`.
  - PC and Android upload 512 KB at a time for as long as the frame has room, then draw everything once out of sight, so nothing stutters when it first comes into view. The Switch uploads 4 MB a frame and skips that first drawing.
- Limits: 65,534 textures, and 60,000 vertices in a batch (`uint16` indices).
- Drawn up to 1000 m (`WPK_LONG`), 700 m (`WPK_SHORT`) or 500 m (`WPK_GROUND`) away.
- A `minimap.png` is optional, with `minimap_bounds: [min_x, min_z, max_x, max_z]`. Without it there is no minimap.

### 4. The `DLC MAPS` screen and the DLC Manager (`src/menu.c`, `src/dlc.c`)

- **`DLC MAPS` (`MENU_FREEROAM`):** a row of cards like the arcade's area select (`MENU_VS_AREA`), one for each map pack that is on, in alphabetical order, with its picture or a black `"DLC"` card. You choose the starting point (`SPAWN: ...`) and `TIME: DAY / NIGHT`, or go back with `STOCK MAPS`.
- **DLC Manager (`MENU_DLC`):** [`DLC_SYSTEM.md`](DLC_SYSTEM.md) §2.

## What is in a map pack

A ZIP named `.F3DLC`, or a folder `dlc/<pack_id>/`:

```text
my_custom_map/
├── manifest.json       # Pack metadata, spawn points, minimap bounds
├── map.wpk             # WPK2 visual world (day; optional map_night.wpk)
├── map.wcl             # WCL2 spatial-hash collision mesh
├── minimap.png         # Optional top-down radar map
└── thumb.png           # Optional card thumbnail (fallback: "DLC")
```

### An example `manifest.json`

```json
{
  "id": "fura_sandbox",
  "name": "Fura Open Sandbox",
  "author": "FuraHan",
  "version": "1.0.0",
  "type": "map",
  "description": "Open-world test arena: highway straight, multi-level overpass, jump ramps.",
  "capabilities": ["freeroam"],
  "wpk_day": "map.wpk",
  "wcl": "map.wcl",
  "minimap": "minimap.png",
  "minimap_bounds": [-600.0, -600.0, 600.0, 600.0],
  "kill_y": -10.0,
  "spawns": [
    { "name": "Highway Straight", "pos": [0.0, 0.5, 0.0], "yaw_deg": 0.0 },
    { "name": "Overpass Deck",    "pos": [120.0, 12.0, -80.0], "yaw_deg": 90.0 }
  ]
}
```

## Making a map

| Tool | What it does |
|---|---|
| [`tools/pack_custom_map.py`](../../tools/pack_custom_map.py) | Turns an `.obj` or `.glb` scene into a `.F3DLC` pack (`map.wpk`, `map.wcl`, `manifest.json` and a `minimap.png`), ground and walls sorted. With `--make-sample` it makes the `fura_sandbox` test arena |
| [`tools/blender_export_f3map.py`](../../tools/blender_export_f3map.py) | A Blender add-on that exports a scene, with its `SPAWN_*` empties as starting points |

The test arena:

```bash
python3 tools/pack_custom_map.py --make-sample output/dlc_packs/fura_sandbox.F3DLC
```

Your own map:

```bash
python3 tools/pack_custom_map.py my_world.glb output/dlc_packs/my_world.F3DLC \
  --id my_world \
  --name "My Custom World" \
  --author "YourName"
```

An `.obj` needs its `.mtl` file and the pictures beside it. The tool says so when a texture is missing and uses a plain one.

Then choose `EXTRAS > DLC MANAGER > IMPORT .F3DLC FILE`, or put `my_world.F3DLC` into `dlc/`.

## Files

| File | What is in it |
|---|---|
| [`src/collide.h`](../../src/collide.h), [`src/collide.c`](../../src/collide.c) | `WCL2` loader (`col_load`, `col_free`), `col_ground_ex`, `col_wall_push`, `COL_SURF_*` |
| [`src/car.h`](../../src/car.h), [`src/car.c`](../../src/car.c) | `car_set_custom_map`, `car_cmap_active`, CLASSIC mode (§1b), Open Roam in the stock cities |
| [`src/cmapphys.h`](../../src/cmapphys.h), [`src/cmapphys.c`](../../src/cmapphys.c) | NATIVE mode: `cmapphys_attach/detach/place`, the override handler, `wheel_ground`, `gather_walls`, `course_hit`; Open Roam's `cmapphys_roam` (no reverse limit on the stock cities) |
| [`src/phys/rc_runtime.h`](../../src/phys/rc_runtime.h), [`tools/recomp/mkrcfn.py`](../../tools/recomp/mkrcfn.py) | `RC_ENTRY` override hook, `rc_on_override`, generated `src/phys/rc_fn.h` (`RCF_*_ADDR`, `RC_OVR_FN`) |
| [`src/car.c`](../../src/car.c) | `car_set_cmap_native`, the NATIVE per-frame branch (safe pose, kill plane, water), `effect_to_map` for CLASSIC |
| [`src/dlc.h`](../../src/dlc.h), [`src/dlc.c`](../../src/dlc.c) | `DLC_TYPE_MAPS`, `DLC_TYPE_ROUTES`, `dlc_freeroam_map_count/get`, reads the starting points and `minimap_bounds` |
| [`src/app.c`](../../src/app.c) | Loads and frees the map (`G.fr_track`, `G.fr_col`), draws its minimap, puts a fallen car back |
| [`src/menu.h`](../../src/menu.h), [`src/menu.c`](../../src/menu.c) | `MENU_FREEROAM` (`DLC MAPS`), the tabs of `MENU_DLC`, the `DLC MAPS` and Open Roam's `TRAFFIC` pills on `MENU_VS_AREA` (`roam_traffic`, `roam_traffic_key_on`) |
| [`src/hud.c`](../../src/hud.c) | A map's minimap, or none |

## Checking it on Linux

```bash
# Build Linux binary
python3 build.py exe --target linux && python3 build.py package --target linux

# Headless DLC MAPS menu screenshot
SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_GOTO=60 \
  MT3DX_SHOT=18 MT3DX_SHOT_DIR=/tmp/shots MT3DX_AUTOQUIT=20 \
  ./output/linux/Fura3DXPlus output/data --save /tmp/test_save --size 1280x720

# NATIVE physics: launch DLC map 5 (the first DLC map, the sandbox) at spawn 4 (Kerbs & Stairs),
# drive straight at 40 km/h, log each wheel's ground every 4 frames (run from output/, on a copy of the save)
cd output && SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_GOTO=60 MT3DX_FR_MAP=5,4 \
  MT3DX_AUTODRIVE=1 MT3DX_AUTODRIVE_KMH=40 MT3DX_CMAP_LOG=4 MT3DX_AUTOQUIT=30 \
  ../build/linux/Fura3DXPlus data --save /tmp/test_save --size 1280x720 2>&1 | grep cmap_nat
# add MT3DX_CMAP_STEER=1.0,8,1.5 (steer, from s, for s), MT3DX_CMAP_HITLOG=1 (wall faces and pushes),
# MT3DX_CMAP_CLASSIC=1 (force CLASSIC). Sandbox spawns: 0 highway, 2 jump ramp, 3 dirt hill, 4 kerbs & stairs, 5 60 cm ledge

# Open Roam on a stock city through the real menus (UP and OK on the game mode select, the first area card, then OK):
# a U-turn at 12 s (full lock for 5 s at 40 km/h), then the course backwards; roam: lines every 30 frames
# (position, speed, area, km left, wall, traffic and oncoming cars). Add 38:@VIEW;38:@OK;38:@DOWN;38:@DOWN before 38:@RIGHT to flip TRAFFIC
# (VIEW lights the pill, OK flips it, DOWN goes on past DLC MAPS to the cards).
cd output && SDL_VIDEODRIVER=offscreen MT3DX_AUTOSTART=1 MT3DX_GOTO=10 MT3DX_SCRIPT="10:@UP;10:@OK;38:@RIGHT;38:@OK;0:@OK" \
  MT3DX_AUTODRIVE=1 MT3DX_AUTODRIVE_KMH=40 MT3DX_CMAP_STEER=1.0,12,5 MT3DX_CMAP_LOG=30 MT3DX_AUTOQUIT=110 \
  ../build/linux/Fura3DXPlus data --save /tmp/test_save --size 1280x720 2>&1 | grep -E "^roam:|open roam"
```

## Minimap, sky and fog (`v1.3.5`, Full only)

- **Minimap:** a pack's `minimap.png` shows in the arcade's minimap window (`draw_navi` in `src/hud.c`, `hud_set_custom_map`): 400 m across, turned with the car, the red arrow, and a track's gates (the next one orange). A pack without the file has no minimap.
- **The picture:** seen from above, **+x to the right and image row 0 = min z** (yaw 0 = +z points down), covering a square of side `max(width, depth) / 0.9` centred on `minimap_bounds`. PNG, 4096 px at most. The packer draws it this way; a picture drawn the other way up shows mirrored.
- **Sky:** `sky_day` / `sky_night` name a `WPK` dome or box centred on the origin; it is drawn round the camera instead of the city's.
- **Fog:** `"fog": { "near": 50, "far": 2000, "color": [0.6, 0.75, 0.8] }` (metres, colour 0..1). The `FOG` option moves or removes it as it does a city's. Without the key the map keeps the default fog.
