# Fura3DXPlus roadmap

**Current release:** `v1.7.1`, in step with Super3DX+ `v1.3.3`. Every change of every version is in [`CHANGELOG_FURA.md`](../../CHANGELOG_FURA.md); how a feature works is in its guide ([index](../README.md)).

## What comes next

| Version | What | Can it be done? | The hard part |
|---|---|---|---|
| `v1.7.2` | A new Setup app, a setup script for Android devices without a PC, and the first release on GitHub | High | Windows and macOS packages can only be tested on such computers |
| `v1.7.3` | Team battles, 2 or 4 teams | High | CPU drivers that do not block their own team, and the rule for winning |
| Later `v1.7.x` | Big Lobby: LAN and online versus for up to 12 cars | Medium | The arcade's link (`phys_rc.c`) knows 4 cabinets (`NET_PLAYERS = 4`). The other cars need their own smoothing and collisions beside it |
| `v1.8.0` | Your own stories and cutscenes | High | The arcade's stories and cutscenes are data already (`storyinfo.h`, `storycut.h`, `storydemo.h`, `storypre.h`, `rivaldb.h`). It needs a format and tools for them |
| `v1.9.0` | Your own cars | Medium to high | A new 3D model has to sit on the physics of an existing car (`ECarType`), with hitboxes and wheels that fit |
| `v1.10.0` | SP battle and power-ups | High for SP battle, medium to high for power-ups | New rules, HUD and pickups in plain C, and a new packet in `net.c` for versus |
| `v2.0.0` and later | Long-term research | Open | |

### `v1.7.2`: Setup app and GitHub releases

- [x] **The Setup app, made new** ([guide](../features/EDITIONS.md#4-setup-app-toolssetup_gui)): a side menu (Game, Build, Tools, Log), real progress with the time left, and what to do next when a build is done. Not tested on real Windows and macOS computers yet.
- [x] **Earlier builds taken over:** converted data, saves and mods of an earlier Fura3DXPlus or Super3DX+, so nothing is converted twice.
- [x] **Android without a PC** ([guide](../ANDROID_ON_DEVICE.md)): the Termux script asks for the edition and the dumps, follows releases, and has a menu to update and clean up. Not tested on a phone yet.
- [ ] **GitHub releases:** every version tag publishes setup packages for Windows, Linux and macOS with a table of what to download. No game files and no finished game in them.
- [ ] Fixes: touch and key layout in NPC Versus and split screen, the music choice.

### `v1.7.x`: Big Lobby (up to 12 cars)

- [x] `v1.7.0`: NPC Versus and Local Multi with up to 12 cars ([`BIG_LOBBY.md`](../features/BIG_LOBBY.md)). Not tested on Switch yet.
- [x] `v1.7.1`: the cars drive in on the list before a race, each with a lane in its paint behind it, and NPC Versus is a disc in `Versus battle`. Not tested on Switch and phones yet.
- [ ] More polish: speed on Switch and phones, the traffic.
- [ ] `v1.7.3`: **team battles**, 2 teams or 4 teams, in NPC Versus and Local Multi first.
  - The list before the race already comes in from two sides: with 2 teams a side each, with 4 teams a corner each. The lanes take the team's colour, with its name or letter, never the colour alone.
  - To do: choosing the teams in the setup (4 teams need 4 cars or more), how a team wins, the team on the HUD, the minimap and the result page, and CPU drivers that do not block their own team.
  - How a team wins is still open, to be chosen when work on it starts: points for each place, an HP battle, or the first car home.
- [ ] **The network.** Take `net.h` and `vs_host.c` past `NET_PLAYERS = 4`, with fewer and smaller packets for each car. Rooms of 4 stay as they are and still work with Super3DX+.
- [ ] **The lobby.** Room size (4, 8 or 12), a list that scrolls, CPU drivers in the empty seats.
- [ ] **Online.** Both servers (`server/`, `server-py/`) and `tools/vs_server.py` for 12 players.
- [ ] **Spectators in the lobby,** with the camera of `v1.5.0`'s spectator mode.

### `v1.8.0`: stories and a cutscene editor

- [ ] **Learn how the arcade does it.** Write down how its cutscenes are made (`storydemo.h`, `storypre.h`, `storycut.h`): camera moves, the rivals' cars, light and music cues, what starts a dialogue.
- [ ] **Story packs (`src/story_dlc.c`, `src/menu.c`, `src/hud.c`).**
  - A `story.json` with chapters: a stock or DLC course, time of day, music, distance, and 1 to 3 rivals driven by `src/ai.c`.
  - Portraits (PNG), and dialogue before, during and after a race, started by distance or by events. Drawn with `hud_ui_*`, so `menu.bin` stays as it is.
  - A choice between the original 3DX+ story and installed ones, each with its own progress.
- [ ] **Cutscenes.** A JSON timeline for the camera, the cars' places, dialogue and music, with a preview in the game or a small editor.

### `v1.9.0`: cars and makers

It uses the `.glb` / `.obj` to `.wpk` tools of the custom maps.

- [ ] **A packer (`tools/pack_custom_car.py`).** It turns a model (`.glb` / `.obj` with textures) into a `.wpk` car: wheel positions, places for headlights, tail lights, exhaust and neon, paint colours, logos of the car and its maker (PNG).
- [ ] **Physics without changes to `phys_rc.c`.** Each car names a stock car (`ECarType`) for its handling and engine sound. It can scale the `CHitDriver` hitbox and the wheels (`STireDimension`), and shift power, torque, grip and turning.
- [ ] **Car select (`src/menu.c`, `src/cardb.h`).**
  - DLC cars by maker, beside the stock makers.
  - The full card, paint and saving (a new field with `dlc_car_id`).
  - In versus, somebody without the car sees the stock car it is based on, so everybody can still race together.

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
- [ ] `v1.7.0` on Switch: the speed with 12 cars, in handheld mode first. On Android phones that report a controller they do not have.
- [ ] `v1.7.1` on Switch and Android: the list before a race, and the four discs by touch.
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

## Decisions

### Split-screen and versus stay part of the game

They will not become DLC:

1. **They are engine code.** They reach into `app.c` (`local_race_frame()`), several copies of `phys_rc.c` (`car_multi_sim()`), input for each player (`app_input_p`, `app_axis_p`, `app_rumble_p`), `hidLaShowControllerSupport` on Switch, 16-finger touch on Android and the drawing of several views (`LOCAL_VP[4]`). A data pack cannot load any of that.
2. **They cost nothing when you play alone:** hardly any program size, and no time or memory in a race.
3. **As a DLC they would only get in the way:** one more thing to install, and versions that do not match.

So the engine holds split-screen, LAN and ZeroTier versus, the CPU drivers (`ai.c`), the cameras, the Lab, input, the renderers and the `.F3DLC` loader. Packs hold content: maps, courses, later cars and stories, and perhaps extra rules such as the power-ups.
