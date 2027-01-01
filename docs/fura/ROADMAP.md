# Fura3DXPlus roadmap

**Current release:** `v1.8.0`, in step with Super3DX+ `v1.3.3`. Every change of every version is in [`CHANGELOG_FURA.md`](../../CHANGELOG_FURA.md); how a feature works is in its guide ([index](../README.md)).

## What comes next

| Version | What | Can it be done? | The hard part |
|---|---|---|---|
| Later `v1.8.x` | Big Lobby: LAN and online versus for up to 12 cars | Medium | The arcade's link (`phys_rc.c`) knows 4 cabinets (`NET_PLAYERS = 4`). The other cars need their own smoothing and collisions beside it |
| Later `v1.8.x` | Tracks from Assetto Corsa mods: free driving, time attack and races against CPU drivers (NPC Versus, Local Multi), with a converter for Windows and Linux | Medium | The CPU drivers and the places in a race only know the arcade's roads. They need a list of the track's road beside them, and the wheels' state must be kept for each car |
| Later `v1.8.x` | More for modded cars: their own handling | Medium to high | The arcade's physics (`phys_rc.c`) know a car by its type (`ECarType`): hitbox, wheels and tyres come with it |
| `v1.9.0` | Your own stories and cutscenes | High | The arcade's stories and cutscenes are data already (`storyinfo.h`, `storycut.h`, `storydemo.h`, `storypre.h`, `rivaldb.h`). It needs a format and tools for them |
| `v1.10.0` | SP battle and power-ups | High for SP battle, medium to high for power-ups | New rules, HUD and pickups in plain C, and a new packet in `net.c` for versus |
| `v2.0.0` and later | Long-term research | Open | |

### Big Lobby (up to 12 cars)

- [x] `v1.7.0`: NPC Versus and Local Multi with up to 12 cars ([`BIG_LOBBY.md`](../features/BIG_LOBBY.md)).
- [x] `v1.7.1`: the cars drive in on the list before a race, each with a lane in its paint behind it, and NPC Versus is a disc in `Versus battle`.
- [ ] More polish: speed on phones, the traffic.
- [x] `v1.7.3`: team battles, new screens for local races, a benchmark, and the 3D's resolution in split screen ([`TEAM_BATTLE.md`](../features/TEAM_BATTLE.md)).
- [ ] **The network.** Take `net.h` and `vs_host.c` past `NET_PLAYERS = 4`, with fewer and smaller packets for each car. Rooms of 4 stay as they are and still work with Super3DX+.
- [ ] **The lobby.** Room size (4, 8 or 12), a list that scrolls, CPU drivers in the empty seats.
- [ ] **Online.** Both servers (`server/`, `server-py/`) and `tools/vs_server.py` for 12 players.
- [ ] **Spectators in the lobby,** with the camera of `v1.5.0`'s spectator mode.

### `v1.8.x`: Custom Car Framework

New cars as mods, added to the game beside its own ([`CUSTOM_CARS.md`](../features/CUSTOM_CARS.md)).

- [x] `v1.8.0`: cars from Assetto Corsa mods, with a [converter](https://github.com/FuraHan/Fura3DXPlus-CarConverter) that has a window. They stand in the car select by maker and drive as a stock car (`ECarType`), with their own engine sound, dials and number of gears. In a versus, somebody without the car sees the stock car.
- [ ] **Own gears in a LAN and online versus.**
- [ ] **A handling of its own:** the `CHitDriver` hitbox and the wheels (`STireDimension`) scaled, power, torque, grip and turning shifted, without changes to `phys_rc.c`.
- [ ] **Cars from `.glb` / `.obj` models,** for makers without an Assetto Corsa mod.

### `v1.9.0`: stories and a cutscene editor

- [ ] **Learn how the arcade does it.** Write down how its cutscenes are made (`storydemo.h`, `storypre.h`, `storycut.h`): camera moves, the rivals' cars, light and music cues, what starts a dialogue.
- [ ] **Story packs (`src/story_dlc.c`, `src/menu.c`, `src/hud.c`).**
  - A `story.json` with chapters: a stock or DLC course, time of day, music, distance, and 1 to 3 rivals driven by `src/ai.c`.
  - Portraits (PNG), and dialogue before, during and after a race, started by distance or by events. Drawn with `hud_ui_*`, so `menu.bin` stays as it is.
  - A choice between the original 3DX+ story and installed ones, each with its own progress.
- [ ] **Cutscenes.** A JSON timeline for the camera, the cars' places, dialogue and music, with a preview in the game or a small editor.

### `v1.10.0`: other kinds of versus

- [ ] **SP battle.** Everybody starts with an SP bar. Falling behind and hitting walls or traffic drain it, and whoever reaches 0 loses. For versus, split-screen and one player against CPUs, with an SP bar in `hud.c` and its state sent in `net.c`.
- [ ] **Power-ups.** Pickups on the road, drawn in 3D (`render.c`), and slots for them in the HUD (`hud.c`): nitro, a shot, a shock, a shield, a repair. A choice in the rules or a `.F3DLC` pack; normal versus does not change.

### `v2.0.0` and later

- [ ] **Online play between players without a server**, beside ZeroTier and LAN. Put off earlier.

### Smaller things for later

- Saved replays (`.f3rep`) and an `OPTION > REPLAYS` list. A file has to carry the race's setup: card, car, paint, aero, rivals, time zone.
- CPU rivals on DLC maps and tracks (which have none of the arcade's road data), and in story, 10 outrun and Open Roam. Traffic on tracks, and lighting of a track's own.
- Video recording on Switch and Android (PC only so far).
- The arcade's own road areas for custom tracks: research only, since the NATIVE physics drives any mesh.

## Still to test

- [ ] `v1.4.2`, `v1.5.0`, `v1.5.1`, `v1.6.1` and `v1.6.2` on Switch and Android.
- [ ] `v1.6.0` on Switch: the mods have never run there.
- [ ] `v1.7.0` on Android phones that report a controller they do not have.
- [ ] `v1.7.1` on Switch and Android: the list before a race, and the four discs by touch.
- [ ] `v1.7.2`: the setup window on real Windows and macOS computers, the Termux script on a phone, touch in NPC Versus and split screen on a phone.
- [ ] `v1.8.0`: the start and the car converter on a real Windows PC; on a phone, importing many packs, the key layout in split screen and the sound of 12 cars.
- [ ] DLC courses, and Free Cam photos in the Switch Album and Android's gallery, on real devices.

## Released

| Version | What | Guide |
|---|---|---|
| `v1.1.0`, `v1.1.1` | The `deko3d` renderer on Switch: 60 FPS with 4 players (30 to 42 with Mesa) and an NRO 5.1 MB smaller | [`DEKO3D_SWITCH.md`](../platforms/DEKO3D_SWITCH.md) |
| | Eight cameras, camera distance (`V`), Stationary Cinematic Cam | [`CAMERA_MODES.md`](../features/CAMERA_MODES.md) |
| | DLC packs, DLC Manager, your own music (replaced by the mods in `v1.6.0`) | [`DLC_SYSTEM.md`](../features/DLC_SYSTEM.md) |
| `v1.2.0` | Experimental Lab | [`EXPERIMENTAL_LAB.md`](../features/EXPERIMENTAL_LAB.md) |
| `v1.2.1` | Sound and blinking HUD signs for each player in split-screen; packs are called `.F3DLC` | [`LOCAL_MULTIPLAYER.md`](../features/LOCAL_MULTIPLAYER.md) |
| `v1.3.0` | Open Free Roam, custom maps (`WPK2`, `WCL2`), the `DLC MAPS` screen, the map packer and the Blender exporter | [`OPEN_FREEROAM_AND_CUSTOM_MAPS.md`](../features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md) |
| `v1.3.1` | Lite and the Setup GUI; touch in more places; fixes for white textures and a missing route arrow on Switch | [`EDITIONS.md`](../features/EDITIONS.md) |
| `v1.3.2` | Free Cam with photos and video | [`CAMERA_MODES.md`](../features/CAMERA_MODES.md) §5 |
| | Replay from the pause menu | [`REPLAY_SYSTEM.md`](../features/REPLAY_SYSTEM.md) |
| | The arcade's own physics on custom maps (NATIVE) | [§1a](../features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md) |
| | `FPS + MS`, `SPEED UNIT`, a camera distance for each camera, `BACK UP SAVE` (the last 5 in `backups/`) | |
| `v1.3.3` | DLC courses: routes on the stock cities (Tier A), tracks with gates and laps (Tier B). Built and checked on Linux | [`CUSTOM_COURSES.md`](../features/CUSTOM_COURSES.md) |
| `v1.3.4` | Super3DX+ 1.3.0: hosting online without an open port | [`CROSSPLATFORM_NET.md`](../features/CROSSPLATFORM_NET.md) §7 |
| `v1.3.5` | A live minimap, sky and fog for tracks (and the DLC Kit, removed in `v1.5.2`) | [`CUSTOM_COURSES.md`](../features/CUSTOM_COURSES.md) |
| `v1.4.0` | Mini and Micro (data 3.2 GB to 507 MB), a small APK with a data zip | [`EDITIONS.md`](../features/EDITIONS.md) |
| `v1.4.1` | PS3 (Micro, Mini) and PSP (Micro), experimental. The PSP races on a real console, at 5 to 15 fps | [Fura3DXPlus-PS3](https://github.com/FuraHan/Fura3DXPlus-PS3), [Fura3DXPlus-PSP](https://github.com/FuraHan/Fura3DXPlus-PSP) |
| `v1.4.2` | Super3DX+ 1.3.2; first fixes from real PS3 and PSP consoles; the web version, experimental. Its versus works over LAN | [Fura3DXPlus-Web](https://github.com/FuraHan/Fura3DXPlus-Web) |
| `v1.5.0` | CPU drivers as fast as the 3DX+ ghosts, with attack, defence, styles and a level each | [`AI_NPC.md`](../features/AI_NPC.md) |
| | Spectator mode | [`CAMERA_MODES.md`](../features/CAMERA_MODES.md) §6 |
| `v1.5.1` | Super3DX+ 1.3.3. Smoother menus with larger touch rows; the course and the CPUs' cars can be chosen in Local Multi and NPC Versus. PS3, PSP and web have their own repositories | [`LOCAL_MULTIPLAYER.md`](../features/LOCAL_MULTIPLAYER.md) |
| `v1.5.2` | A damaged `.F3DLC` pack is refused as a whole; damaged maps and models no longer crash the game. The DLC Kit is removed | [`DLC_SYSTEM.md`](../features/DLC_SYSTEM.md) |
| `v1.6.0` | Mods: liveries, name plates and music packs, made in the game and shared as `.f3mod`. The DLC Manager is in EXTRAS, and DLC music is gone | [`MODS.md`](../features/MODS.md) |
| `v1.6.1` | One button look in every menu, and DLC cards that slide | |
| `v1.6.2` | A new Free Cam: 14 cameras in groups, a drone with weight, a chase car driven by an ACE, collision with the map | [`CAMERA_MODES.md`](../features/CAMERA_MODES.md) §5 |
| | SHOWCASE, film shots of a standing car | [`CAMERA_MODES.md`](../features/CAMERA_MODES.md) §3 |
| `v1.7.0` | Races of up to 12 cars in NPC Versus and Local Multi, a `RANDOM` car, loading pages with all the cars | [`BIG_LOBBY.md`](../features/BIG_LOBBY.md) |
| | `AUTO FOCUS`: the spectator camera changes the car by itself | [`CAMERA_MODES.md`](../features/CAMERA_MODES.md) §6 |
| `v1.7.1` | The cars drive in on the list before a big race; NPC Versus is a disc in `Versus battle` | [`BIG_LOBBY.md`](../features/BIG_LOBBY.md) |
| `v1.7.2` | A new Setup app that updates itself and can take over an earlier build, ready to start on Windows, Linux and macOS, and releases on GitHub | [`EDITIONS.md`](../features/EDITIONS.md) §4 |
| | The Termux script asks for the edition, follows releases, updates and cleans up | [`ANDROID_ON_DEVICE.md`](../ANDROID_ON_DEVICE.md) |
| `v1.7.3` | Team battles with 2 to 6 teams, a random start order and random parts | [`TEAM_BATTLE.md`](../features/TEAM_BATTLE.md) |
| | New screens for local races: cars coming in, a short list, a result page | [`RACE_SCREENS.md`](../features/RACE_SCREENS.md) |
| | A benchmark in `EXTRAS`, and a race HUD for watched races | [`BENCHMARK.md`](../features/BENCHMARK.md) |
| | On Switch: the start video, shorter loading before a local race, Joy-Con names in the Free Cam | [`SWITCH.md`](../platforms/SWITCH.md) |
| `v1.8.0` | Modded cars from Assetto Corsa mods, with their own engine sound, dials and up to 10 gears, and characters who run | [`CUSTOM_CARS.md`](../features/CUSTOM_CARS.md) |
| | No stutter from the title to the main menu; the Free Cam's tail light trails and the MPH display fixed | [`OPTIMIZATION.md`](../dev/OPTIMIZATION.md) R6 |

## Decisions

### Split-screen and versus stay part of the game

They will not become DLC:

1. **They are engine code.** They reach into `app.c` (`local_race_frame()`), several copies of `phys_rc.c` (`car_multi_sim()`), input for each player (`app_input_p`, `app_axis_p`, `app_rumble_p`), `hidLaShowControllerSupport` on Switch, 16-finger touch on Android and the drawing of several views (`LOCAL_VP[4]`). A data pack cannot load any of that.
2. **They cost nothing when you play alone:** hardly any program size, and no time or memory in a race.
3. **As a DLC they would only get in the way:** one more thing to install, and versions that do not match.

So the engine holds split-screen, LAN and ZeroTier versus, the CPU drivers (`ai.c`), the cameras, the Lab, input, the renderers and the `.F3DLC` loader. Packs hold content: maps, courses, later cars and stories, and perhaps extra rules such as the power-ups.
