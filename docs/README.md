# Fura3DXPlus Documentation Index

Documentation is organized into **Fura3DXPlus feature guides** (`features/`), **platform build & backend guides** (`platforms/`), **Fura developer references** (`dev/`), **Fura planning** (`fura/`), and **engine & upstream references** (`docs/` root and `upstream/`).

---

## Fura3DXPlus Feature & Fork-Porting Guides (`docs/features/`)

| Guide | Covers |
|---|---|
| [`EDITIONS.md`](features/EDITIONS.md) | Full, Lite, Mini and Micro editions, small APK + data zip, and the Rust Setup GUI (`tools/setup_gui/`) |
| [`OPEN_FREEROAM_AND_CUSTOM_MAPS.md`](features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md) | Open Free Roam (`v1.3.0`), `.F3DLC` custom open-world maps (`WPK2` + `WCL2`), authentic `phys_rc.c` momentum projection, `DLC MAPS` card carousel, `pack_custom_map.py` & Blender exporter |
| [`LOCAL_MULTIPLAYER.md`](features/LOCAL_MULTIPLAYER.md) | 2P/3P/4P split-screen architecture, per-player split-screen audio (`v1.2.1`), per-slot HUD & blink timers, Switch pad-only & native controller pairing, handheld pacing fixes |
| [`AI_NPC.md`](features/AI_NPC.md) | CPU drivers (`ai.c`): path search, steering, attack and defence, levels and styles measured against the 3DX+ ghosts, `NPC VERSUS` |
| [`CROSSPLATFORM_NET.md`](features/CROSSPLATFORM_NET.md) | Switch ↔ PC/Android LAN & Online Versus over Horizon OS `bsd:u`/`nifm`, `zerotier-nx` dual-socket hosting & `ztnx:ctl` IPC, UPnP & subnet broadcast fixes, `vs_server.py` sync |
| [`CAMERA_MODES.md`](features/CAMERA_MODES.md) | 8 camera modes (Dynamic Chase, Action, Mounted, Drift, FPV Drone, adaptive Hood + mirror), global Camera Distance (`V`), Stationary Cinematic Cam (`B`/`SELECT`), Free Cam (pause menu) |
| [`REPLAY_SYSTEM.md`](features/REPLAY_SYSTEM.md) | Replay (`v1.3.2`): a compact 30 Hz recording of a single-player race, watched from the pause menu's REPLAY pill with a timeline and the Free Cam's cameras (saved files planned) |
| [`DLC_KIT.md`](features/DLC_KIT.md) | **Built** (`v1.3.5`): Rust DLC creator tools (CLI + GUI) for `.F3DLC` packs, `.wpk` / `.wcl` |
| [`DLC_SYSTEM.md`](features/DLC_SYSTEM.md) | `.F3DLC` ZIP + unpacked `manifest.json` loader, `DLC MANAGER` UI, PC native file picker, `dlc_state.cfg` persistence |
| [`CUSTOM_BGM.md`](features/CUSTOM_BGM.md) | `CUSTOM MUSIC` (`bgm/` folder), multi-track BGM DLC packs, native `.ogg`/`.flac`/`.mp3`/`.wav` decoders (`dr_libs` + `stb_vorbis`) & PC `ffmpeg` pipe |
| [`EXPERIMENTAL_LAB.md`](features/EXPERIMENTAL_LAB.md) | Sandboxed Experimental Lab (`v1.2.0`) with presets & sliders for car/traffic scaling, camera scaling, turning sharpness, physics/speed penalty, and scaled hitboxes/effects/lamps |

---

## Platform Build, Backend & Runtime Guides (`docs/platforms/`)

| Guide | Covers |
|---|---|
| [`UNIFIED_SETUP.md`](platforms/UNIFIED_SETUP.md) | Unified `setup.sh` / `setup.bat` / `setup.py`, shared `output/` layout (zero data duplication), portable toolchains |
| [`SWITCH.md`](platforms/SWITCH.md) | Nintendo Switch 1 (`deko3d` default / `--mesa` fallback) build, SD card install, controls, custom `--icon` pipeline, and Horizon OS runtime hardening (`clkrst`, `nxport.h`, `--wrap`) |
| [`DEKO3D_SWITCH.md`](platforms/DEKO3D_SWITCH.md) | Native Switch `deko3d` (`dkgl`) backend, `uam` `.dksh` shader pipeline (51/51 shaders), VRAM allocator, real Switch benchmarks (locked 60 FPS in 4P split-screen) |
| [`ANDROID.md`](platforms/ANDROID.md) | Android `arm64-v8a` Vulkan/GLES3 APK pipeline (`--embed` & `--no-embed`), Tabletop Face-to-Face split-screen, resizable touch controls + `TOUCH GAS: AUTO`, 4-gamepad routing |
| [`PS3_PSP.md`](platforms/PS3_PSP.md) | PlayStation 3 and PSP ports (`v1.4.1`, experimental): what works, build, install |

---

## Fura Developer References (`docs/dev/`)

| Guide | Covers |
|---|---|
| [`UI_REFERENCE.md`](dev/UI_REFERENCE.md) | Menu state machine, `hud_ui_*` primitives, `anm` sprites, `pack_fura_discs.py` custom baked arcade discs/headlines, screenshot catalogs |
| [`MULTIPLATFORM_RULES.md`](dev/MULTIPLATFORM_RULES.md) | PC vs handheld/console adaptation: capability flags, always-available pause, split-screen pacing |
| [`AGENT_REFERENCE.md`](dev/AGENT_REFERENCE.md) | Details behind `AGENTS.md`: repo map, output layout, setup commands, UI / Switch rules, area invariants |
| [`RELEASE.md`](dev/RELEASE.md) | Release bump: every version string to change, tag rules, and how to split one file across commits |
| [`OPTIMIZATION.md`](dev/OPTIMIZATION.md) | Optimization audit: implemented build speedups, planned Switch runtime work (deko3d barriers, background loader), and measured non-wins |

---

## Fura Planning (`docs/fura/`)

| Doc | Covers |
|---|---|
| [`ROADMAP.md`](fura/ROADMAP.md) | Released milestones and upcoming phases (custom routes & tracks, replays, stories, custom cars, alt VS modes) with feasibility notes |

---

## Engine & Upstream References (`docs/`)

| Guide | Covers |
|---|---|
| [`ARCHITECTURE.md`](ARCHITECTURE.md) | Static i386 recompilation architecture, build-independent address maps, platform capability hooks |
| [`BUILDING.md`](BUILDING.md) | Upstream manual build reference (Windows/Linux/macOS/Pi/Android) |
| [`ANDROID_ON_DEVICE.md`](ANDROID_ON_DEVICE.md) | Building the entire game directly on an Android device via Termux |
| [`PI.md`](PI.md) | Raspberry Pi 5 KMS/DRM 480i composite CRT guide |
| [`INPUT.md`](INPUT.md) | Keyboard, gamepad, steering wheel / FFB, touch, and HUD options reference |
| [`dev/BUTTON_MAP.md`](dev/BUTTON_MAP.md) | Every key and button already in use (menus, race, fixed, Free Cam): check before binding a new one |
| [`VERSUS.md`](VERSUS.md) | LAN/Online Versus hosting, netcode, protocol versions, and firewall notes |
| [`TESTING.md`](TESTING.md) | Headless test hooks (`MT3DX_*`), local multi-client VS testing, C unit tests |
| [`BUILDS.md`](BUILDS.md) | Known arcade dump builds (Japan vs Export 3DX+), address maps, and engine notes |
| [`RECORDS.md`](RECORDS.md) | Sharing Time Attack `.rec` record files |
| [`STAGEFX.md`](STAGEFX.md) | Oncoming traffic and moving stage scenery (`src/stagefx.c`) |
| [`upstream/`](upstream/Re3DXPlus-README.en.md) | Upstream Re3DX+ READMEs (English & Chinese) |
