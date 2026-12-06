# The world's moving scenery

What the arcade shows going on around the road, and where each piece is in the port. Addresses are the Export 3DX+ build's; the
tools find every table from the exported symbols, so the Japan build converts the same way.

## Oncoming traffic

`yt::COnComerManager` (recompiled, `phys_rc.c`) keeps up to six cars in the opposite lane of a course that has one.
`car.c` reads each with `CSeq::GetInfoOnComerDisp` and the model `clCarDispManager::setupOnComerCar` asked for (type 0x2c
KZH100G, 0x2d the truck, 0x2a RC2, else NZE121: the traffic's own models). `app.c` draws them with the traffic.

Their headlights (`nsCarDispManager::clOnComerCarManager`, update 0x89778d0): `data/effect/car_frontlight2.igb` at each
model's `HL_NULL_L1` and `HL_NULL_R1`, scaled 1.2 x 4 x s, where s grows 3.2 / 8 a frame for the first 8 frames a car is
shown and then is its distance / 600, kept to 1 .. 3.2. Drawn SRC_ALPHA, ONE, by day and at night (the arcade's view mask 4
is drawn always).

## What goes by (`src/stagefx.c`)

- **Triggers** (`clStageEffectObjectManager::update` 0x860ad64, table 0x93e0100): 94 rows of area, stretch (from, to in m),
  time of day (morning, night or both) and the object. While the race runs (play state 2) the player's place
  (`CSeq::GetInfoMyCarPlace`) wakes each row once as it enters the stretch; a row is ready again once the player is in
  another area.
- **Trace objects** (`clStageTraceObjectManager`, awake 0x8611814, update 0x8611ac8): 27 objects (airliners, airships,
  the helicopter, the monorail, the Yurikamome, the Nagoya trains, the tanker, the water bus, the Fukuoka airliner). Each
  follows the points `A_01`.. of its group in the kind's route IGB, a leg every frames / (points - 1) frames, turning between
  the points' rotations; past the last point it is hidden. Drawn to the camera's far plane (the arcade links them into
  the race view).
- **Fireworks** (`clFireWorkManager`, update 0x860ec60; misc details 0..3): eight at the detail's place, each waiting
  rand % 200 frames, then the trail (`fireworks02.igb`, 120 frames, 2 x, 70 down) and the burst (`fireworks01.igb`, 14 x,
  500 up, 267 frames, its four colour nodes fading in `fireworks_Animation_updata`'s steps) in one of ten colours, facing
  the camera; every third launch plays `hanabi1`, every third burst `hanabi2`, at (10000 - distance) / 8000 kept to
  0.4 .. 1, times 1.3. They start again while the player is in their stretch, and finish once past its end.
- **The train** (`clTrain`, misc details 65 and 66): `sk_mono_wg_M` / `_N` shown in its own place from then on.
- **Birds** (`clBirdManager`, ctor 0x8615cc8, update 0x8616f90; misc details 32..64 = birds 0..32, mornings): a flock of
  camera-facing quads (`bird_hato.igb` pigeons, `bird_kamome.igb` gulls) whose texture flips through its frames (the IGB's
  texture-matrix sequences, looped over their 0.483 s and 0.317 s). Each flies its route in `bird_route.igb` (`A_00`..`A_10`),
  100 frames a leg, at its table scale, shrinking to nothing over the last three legs. `marunouchi_birdA01` has no route in the
  IGB and is left out. On Time Attack's Hakone courses birds 24..29 fly only at `data/orvis.lua`'s `hakone1..6` km/h or over.
  Drawn in the sky's view (mask 1), after the sky box.
- **Speed cameras' flashes** (`clOrvis`, misc details 12..31, Time Attack only): passing camera n at `orvis<n>` km/h
  (`data/orvis.lua`) or over plays `cons_g__flash_orvis.anm` (anime 0x23: a red veil and an orange glow from the top, 20
  frames) over the screen; the HUD draws it (`hud_orvis_flash`). Not detail 18 on course 12, nor 30 on course 1.
- **Shooting stars** (`clMeteoManager`, misc details 6..11, nights on Hakone, Time Attack only): `meteoric_swarm.igb`'s area
  for that detail (`ouro_area02`..`fukuro_area02`) runs 200 frames at `setAnimFrame(frame * 10 ms)` when the car passes at
  `hakone1..6` km/h or over; its planes' animation is baked. Drawn in the sky's view, to 600000.
- **Cherry petals** (`clCherryblossumManager`, misc details 4 and 5 on the C1): 6 petals before the camera and 55 falling
  ahead, while the car is in the zone 8400 < |x| < 12600, 26000 < |z| < 26800; their pace and size by
  `SInfoCarEffect`'s speed (about 200 per km/h: the bands at about 42 and 183 km/h).
- **Factory smoke** (`clFactorySmokeManager`, always): 16 plumes at `factory_smoke_position.igb`'s places (Ooi, Daikoku,
  the Kawasaki and Yokohama factories), one of three variants each (`rand() % 3`), their textures scrolling over 11.98 s;
  fogged, view 2.
- **The Nagoya billboard** (`clDrillerBillboardManager`, Nagoya only): `nk_neon65.igb`'s logo and one of four signs by
  the car's distance from (5800, -9600): (d - 480) / 350, kept to 0..3. Unfogged at night (its own view, 0x20).

`tools/stage/pack_stagefx.py` (run by `tools/pipeline.py gen`) writes `src/stagefxdb.h` (the tables, routes, the
fireworks' baked quads and the lamps' places) and the models to `data/stagefx/`.

## Test switches

| Switch | What it does |
|---|---|
| `MT3DX_STAGEFX_LOG=1` | logs each area entered, each object woken, the fireworks' states (also on with `MT3DX_LOG`) |
| `MT3DX_STAGEFX_PIN=<i>[:<k>]` | trace object i always going and drawn ahead of the player's car (k times the camera's distance) |
| `MT3DX_STAGEFX_FWTEST=1` | the fireworks kept 300 m ahead of the car |
| `MT3DX_LAMPTEST=<size>` | the oncoming headlights on the player's car, turned to face the chase camera |
| `MT3DX_NO_FIREWORKS=1` | no fireworks drawn |
| `MT3DX_NO_SMOKE=1` | no factory smoke drawn |
| `MT3DX_SMOKETEST=1` | the first smoke plume kept 300 m ahead of the car |
| `MT3DX_ORVISTEST=1` | every speed camera flashes and every shooting star shows, whatever the speed; `=2` also loops the flash's first 10 frames, for screenshots |
| `MT3DX_ONCOMER=0` | no oncoming traffic; `MT3DX_ONCDBG=1` logs their count and the nearest |
