# Fura3DXPlus documentation

## Features (`features/`)

How each Fura3DXPlus feature works, written so that other Super3DX+ forks can port it.

| Guide | Covers |
|---|---|
| [`EDITIONS.md`](features/EDITIONS.md) | Full, Lite, Mini and Micro, the small APK with a data zip, and the Setup app (`tools/setup_gui/`) |
| [`LOCAL_MULTIPLAYER.md`](features/LOCAL_MULTIPLAYER.md) | Split-screen for 2 to 4 players: sound and HUD for each player, controller pairing on Switch, frame pacing on handhelds |
| [`AI_NPC.md`](features/AI_NPC.md) | CPU drivers (`ai.c`): path search, steering, attack and defence, levels and styles measured against the 3DX+ ghosts, power for each course, NPC Versus |
| [`RACE_SCREENS.md`](features/RACE_SCREENS.md) | The screens of a local race: the cars coming in, the short list, the result page |
| [`TEAM_BATTLE.md`](features/TEAM_BATTLE.md) | Team battles with 2 to 6 teams in NPC Versus and Local Multi, random start order, random parts for the cars |
| [`BENCHMARK.md`](features/BENCHMARK.md) | `EXTRAS > BENCHMARK`: three fixed races driven by CPU drivers, and a report with the device and its graphics settings |
| [`TEST_VERSION.md`](dev/TEST_VERSION.md) | `build.py test`: a second game beside the usual one whose tests run by themselves; you watch and answer |
| [`CROSSPLATFORM_NET.md`](features/CROSSPLATFORM_NET.md) | LAN and online versus between Switch, PC and Android: Switch sockets (`bsd:u`, `nifm`), hosting over ZeroTier (`zerotier-nx`, `ztnx:ctl`), UPnP and broadcast fixes, clock sync with `vs_server.py` |
| [`OPEN_FREEROAM_AND_CUSTOM_MAPS.md`](features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md) | Open Roam in the stock cities, and `.F3DLC` open-world maps: `WPK2` models, `WCL2` collision, NATIVE and CLASSIC physics, the `DLC MAPS` screen, `pack_custom_map.py` and the Blender exporter |
| [`CUSTOM_COURSES.md`](features/CUSTOM_COURSES.md) | DLC courses: routes on the stock cities (Tier A), tracks built from scratch with gates, laps and splits (Tier B), `pack_custom_course.py` |
| [`DLC_SYSTEM.md`](features/DLC_SYSTEM.md) | The `.F3DLC` loader and `manifest.json`, the DLC Manager screen, the file picker on PC, `dlc_state.cfg` |
| [`CUSTOM_CARS.md`](features/CUSTOM_CARS.md) | Car packs made from Assetto Corsa mods: car select, engine sound, dials, own gears, versus, the manifest's fields |
| [`MODS.md`](features/MODS.md) | Liveries, name plates and music packs with their editors, the `.f3mod` format, the file list on Switch |
| [`CAMERA_MODES.md`](features/CAMERA_MODES.md) | The 8 cameras, camera distance (`V`), SHOWCASE, the camera of a standing car (`B` / `SELECT`), the Free Cam and spectator mode |
| [`REPLAY_SYSTEM.md`](features/REPLAY_SYSTEM.md) | Replay from the pause menu: a 30 Hz recording of a single-player race, with a timeline and the Free Cam's cameras (saved files are planned) |
| [`EXPERIMENTAL_LAB.md`](features/EXPERIMENTAL_LAB.md) | The Lab: presets and sliders for car, traffic and camera size, speed penalty, power, grip, turning and game speed |

## Platforms (`platforms/`)

| Guide | Covers |
|---|---|
| [`UNIFIED_SETUP.md`](platforms/UNIFIED_SETUP.md) | `setup.sh`, `setup.bat` and `setup.py`, the shared `output/` folder, the toolchains it downloads |
| [`SWITCH.md`](platforms/SWITCH.md) | Nintendo Switch 1: build, install, controls, custom icon, and the fixes Horizon OS needs (`clkrst`, `nxport.h`, `--wrap`) |
| [`DEKO3D_SWITCH.md`](platforms/DEKO3D_SWITCH.md) | The Switch `deko3d` renderer (`dkgl`): precompiled shaders, graphics memory, measurements on a real console |
| [`ANDROID.md`](platforms/ANDROID.md) | The Android APK (Vulkan or OpenGL ES, data inside or separate), tabletop split-screen, touch controls and `TOUCH GAS: AUTO`, 4 gamepads |

The PlayStation 3, PSP and browser versions have repositories of their own, guides included: [Fura3DXPlus-PS3](https://github.com/FuraHan/Fura3DXPlus-PS3), [Fura3DXPlus-PSP](https://github.com/FuraHan/Fura3DXPlus-PSP), [Fura3DXPlus-Web](https://github.com/FuraHan/Fura3DXPlus-Web).

## Development (`dev/` and `fura/`)

| Guide | Covers |
|---|---|
| [`UI_REFERENCE.md`](dev/UI_REFERENCE.md) | How menus are drawn: the state machine, `hud_ui_*` widgets, `anm` sprites, baked discs and headlines (`pack_fura_discs.py`), screenshot catalogs |
| [`BUTTON_MAP.md`](dev/BUTTON_MAP.md) | Every key and button in use (menus, race, fixed, Free Cam): check it before you bind a new one |
| [`MULTIPLATFORM_RULES.md`](dev/MULTIPLATFORM_RULES.md) | PC against handhelds and consoles: capability flags, pausing, split-screen pacing |
| [`OPTIMIZATION.md`](dev/OPTIMIZATION.md) | Build and runtime speed: what was done, what is planned for Switch, and what was measured and did not help |
| [`RELEASE.md`](dev/RELEASE.md) | Making a release: every version string to change, tag rules, splitting one file across commits |
| [`ROADMAP.md`](fura/ROADMAP.md) | Released versions and planned ones, with feasibility notes |

## Engine and upstream (`docs/`)

Mostly Super3DX+'s own documents.

| Guide | Covers |
|---|---|
| [`ARCHITECTURE.md`](ARCHITECTURE.md) | How the arcade's i386 code is recompiled, address maps for each game build, platform hooks |
| [`SETUP.md`](SETUP.md) | Super3DX+'s setup guide for players |
| [`BUILDING.md`](BUILDING.md) | Building by hand on Windows, Linux, macOS, Raspberry Pi and Android |
| [`ANDROID_ON_DEVICE.md`](ANDROID_ON_DEVICE.md) | Building the game on an Android device in Termux |
| [`PI.md`](PI.md) | Raspberry Pi 5 with 480i composite output to a CRT |
| [`INPUT.md`](INPUT.md) | Keyboard, gamepads, wheels and force feedback, touch, HUD options |
| [`VERSUS.md`](VERSUS.md) | Hosting LAN and online versus, netcode, protocol versions, firewalls |
| [`GHOST.md`](GHOST.md) | Ghost Versus Battle: racing another player's recorded run |
| [`RECORDS.md`](RECORDS.md) | Sharing Time Attack `.rec` files |
| [`STAGEFX.md`](STAGEFX.md) | Oncoming traffic and moving scenery (`src/stagefx.c`) |
| [`BUILDS.md`](BUILDS.md) | Known arcade dumps (Japan and Export), address maps, engine notes |
| [`TESTING.md`](TESTING.md) | Test hooks (`MT3DX_*`), local versus tests with several clients, C unit tests |
| [`upstream/`](upstream/Re3DXPlus-README.en.md) | The Re3DX+ READMEs in English and [Chinese](upstream/Re3DXPlus-README.zh.md) |
