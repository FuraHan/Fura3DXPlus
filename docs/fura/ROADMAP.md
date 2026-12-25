# Fura3DXPlus Roadmap

> **Current Release:** `v1.5.0` (engine base synced with upstream Super3DX+ `v1.3.2`; Linux / Windows / macOS / Nintendo Switch `deko3d` / Android `arm64-v8a` builds with Open Free Roam & Custom `.F3DLC` Open-World Maps, Local Split-Screen + per-player audio, Tactical AI, Cross-Platform LAN/ZeroTier Versus, 8 Camera Modes + Stationary Cinematic Cam, `.F3DLC` DLC Manager, Custom/DLC Multi-Format BGM, **Experimental Lab**, the vanilla **Fura3DXPlus Lite** edition, and a cross-platform Rust **Setup GUI**).

This roadmap evaluates each proposed feature against Fura3DXPlus's actual engine architecture (`phys_rc.c` statically recompiled i386 physics, `cardb.h` / `minicourse.h` / `story*.h`, `net.h`, `render.c`, and multi-platform Switch/Android/PC targets) and sequences them into realistic milestones.

---

## Feasibility Summary

| Feature | Category | Viability | Primary Technical Constraint |
|---|---|---|---|
| **DLC / Content Pack System** | Core Foundation | **Done (`v1.1.0` / `.F3DLC` in `v1.2.1`)** | `.F3DLC` ZIP + unpacked folder loader, `DLC MANAGER` UI, PC native file picker, Custom Music & multi-track DLC BGM with native `.ogg`/`.flac`/`.mp3`/`.wav` on Switch/Android/PC (see [`DLC_SYSTEM.md`](../features/DLC_SYSTEM.md) & [`CUSTOM_BGM.md`](../features/CUSTOM_BGM.md)) |
| **Custom Cameras & Cinematic Cam** | Experimental | **Done (`v1.1.0`–`v1.1.1`)** | 8 camera modes (`Arcade Chase`, `Dynamic Chase`, `Action`, `Mounted`, `Drift`, `Drone`, adaptive `Hood + mirror`, `Bumper`), global `CAMERA DISTANCE` (`V`), and 4-angle `Stationary Cinematic Cam` across 1P & 4P split-screen (see [`CAMERA_MODES.md`](../features/CAMERA_MODES.md)) |
| **Switch `deko3d` Backend (`dkgl`)** | Experimental | **Done (Default Backend)** | Hardware-verified: **7.7× faster 1P draw** (`1.7 ms`), **locked 60 FPS in 4P split-screen** (`59.8 FPS` 1% low vs. `30–42 FPS` Mesa), **-5.1 MB** NRO (see [`DEKO3D_SWITCH.md`](../platforms/DEKO3D_SWITCH.md)) |
| **Experimental Lab (Physics & Scale)** | Experimental | **Done (`v1.2.0`)** | Sandboxed Play hub mode with presets, car/traffic/camera scaling, momentum & turning modifiers, scaled hitboxes/shadows/effects/lamps (see [`EXPERIMENTAL_LAB.md`](../features/EXPERIMENTAL_LAB.md)) |
| **Open Free Roam & Custom Open-World Maps** | Main (Open World) | **Done (`v1.3.0`)** | Unchained stock Free Roam + `.F3DLC` `WPK2`+`WCL2` open-world maps running on authentic `phys_rc.c` (`CMachine`) physics, arcade `DLC MAPS` carousel, `.obj`/`.glb` & Blender tools (see [`OPEN_FREEROAM_AND_CUSTOM_MAPS.md`](../features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md)) |
| **Fura3DXPlus Lite & Setup GUI** | Core / Distribution | **Done (`v1.3.1`)** | `-DFURA_LITE` 100% vanilla Super3DX+ `v1.2.3` build with all platform/net fixes, side-by-side install identity (own Title ID / package / output dir), and Rust `eframe`/`egui` one-click Setup GUI (see [`EDITIONS.md`](../features/EDITIONS.md)) |
| **Fura3DXPlus Mini** | Core / Distribution | **Done (`v1.4.0`)** | Smaller data copy (3.2 GB to 507 MB) for old Android devices; tested (see [`EDITIONS.md`](../features/EDITIONS.md)) |
| **Free Cam (Drone / Orbit / Follow)** | Experimental | **Done (`v1.3.2`)** | Opened from the pause menu over a frozen scene: drone, orbit and car-parented follow modes, FOV / roll / speed, a freeze / run toggle, and AUTO drive (the arcade pilot or the CPU driver), photo / video capture, NPC Versus support, with pad, keyboard + mouse and twin-stick touch controls (see [`CAMERA_MODES.md`](../features/CAMERA_MODES.md) §5) |
| **Fura DLC Kit (Creator Tools)** | Core / Tooling | **Done (`v1.3.5`)** | Tools rather than a full editor: a Rust CLI + `egui` GUI to pack, validate and inspect `.F3DLC` / `WPK2` / `WCL2`, with a 2D spawn / route editor over the minimap. Blender stays the modelling tool (see [`DLC_KIT.md`](../features/DLC_KIT.md)) |
| **Custom Routes (Existing Cities)** | Main (Tier A) | **Done (`v1.3.3`)** | `phys_rc.c` already exposes all 73 `EAreaId` road areas across Tokyo/Osaka/Hakone/Nagoya/Fukuoka; `.F3DLC` route packs from the course select's `DLC COURSES` carousel, with their own times (see [`CUSTOM_COURSES.md`](../features/CUSTOM_COURSES.md)) |
| **Scratch-Built Custom Tracks (gates, laps, splits)** | Main (Tier B) | **Done (`v1.3.3`; Blender script later)** | A `WPK2` + `WCL2` road on the NATIVE custom-map physics plus manifest gates (`src/track.c`): laps, checkpoints, splits, best times. CPU rivals / traffic on tracks: later |
| **Lightweight Replay System & QoL Bundle** | Core / QoL | **High** | Compact 60 Hz input/state recorder (`src/replay.c`) with zero idle overhead, playback using all 8 camera modes + Cinematic Cam, plus Quick Restart, DLC filters/live reload, HUD/unit/FPS toggles & save backup |
| **Custom Story & Cutscene Editor** | Main | **High** | Story & in-engine cutscenes are already data-driven (`storyinfo.h`, `storycut.h`, `storydemo.h`, `storypre.h`, `rivaldb.h`); JSON chapters + PNG portraits + cutscene camera/dialogue authoring + `ai.c` rivals |
| **Custom Cars (Brands & Card Select)** | Main | **Medium–High** | Custom `.wpk` 3D mesh + textures (reusing Tier B's `.glb`/`.obj` → `.wpk` pipeline) bound to an existing `ECarType` physics base + scaled `CHitDriver` hitboxes/wheels & C-level tuning modifiers |
| **SP / HP Battle & Arcade Power-Ups** | Experimental | **High / Med–High** | Pure C ruleset + HUD + 3D pickup rendering (`render.c`) + custom `net.c` packet extension; works in 1P AI, Local Split-Screen, and 2–4P VS |
| **Big Lobby VS (8–10 Cars)** | Experimental | **Medium** | Arcade cabinet link (`phys_rc.c`) is hardcoded to 4 PCBs (`NET_PLAYERS = 4`); 8–10 cars requires networked ghost/entity interpolation + custom C collision outside the 4-slot link |

---

## Architecture Decision: Should Local Matching Be a DLC or Built-In?

**Recommendation: Keep Local Matching (Local Split-Screen & LAN/ZeroTier Versus) Built-In as Core Engine Functionality — NOT a DLC.**

1. **Deep Engine Coupling:** Local Split-Screen and LAN/ZeroTier Versus are compiled C engine systems touching `app.c` (`local_race_frame()`), multi-instance `phys_rc.c` switching (`car_multi_sim()`), multi-pad input routing (`app_input_p`/`app_axis_p`/`app_rumble_p`), Switch `hidLaShowControllerSupport`, Android 16-finger tabletop touch, and multi-viewport rendering (`LOCAL_VP[4]`). None of this can be hot-loaded as a data pack.
2. **Zero Overhead When Unused:** Keeping it built-in adds negligible binary size and zero runtime/RAM cost during 1P play.
3. **Multiplayer & UX Friction:** Core multiplayer is a headline feature of Fura3DXPlus across Switch, Android, and PC. Gating it behind a separate DLC creates version-mismatch headaches and unnecessary setup friction.
4. **Clean Core vs. DLC Boundary:**
   - **Core Engine (Always Built-In):** Local Split-Screen, LAN/ZeroTier Versus, AI engine (`ai.c`), Camera modes, Experimental Lab, Input drivers, Graphics backends (`GLES` / `Vulkan` / `deko3d`), and the `.F3DLC` Loader/Manager itself.
   - **DLC Packs (Installable / Toggleable / Uninstallable):** Content & optional gameplay extensions — **Custom BGM Packs**, **Custom Car Packs**, **Custom Route/Track Packs**, **Custom Story Packs**, and **Optional Party/VS Ruleset Packs** (e.g., Power-Up / SP Battle presets & assets).

---

## Completed Milestones

### Phase 1 (`v1.1.0`–`v1.1.1`) — Custom Cameras, DLC Foundation, Custom BGM & Switch `deko3d` *(Released)*
- [x] **Switch `deko3d` Graphics Backend (`dkgl`)** — Default Switch backend (`USE_DEKO3D ?= 1`, `--mesa` fallback), 51/51 precompiled `.dksh` shaders, locked 60 FPS in 4P split-screen ([`DEKO3D_SWITCH.md`](../platforms/DEKO3D_SWITCH.md)).
- [x] **8 Camera Modes + Stationary Cinematic Cam** — `Dynamic Chase`, `Action`, `Mounted`, `Drift`, `FPV Drone`, adaptive `Hood + mirror`, global `CAMERA DISTANCE` (`V`), and 4-angle `Stationary Cinematic Cam` ([`CAMERA_MODES.md`](../features/CAMERA_MODES.md)).
- [x] **DLC System & Multi-Format Custom BGM** — `.F3DLC` ZIP + unpacked loader, `DLC MANAGER`, PC file picker, `CUSTOM MUSIC` + multi-track BGM DLC packs, native `.ogg`/`.flac`/`.mp3`/`.wav` decoders across Switch/Android/PC ([`DLC_SYSTEM.md`](../features/DLC_SYSTEM.md), [`CUSTOM_BGM.md`](../features/CUSTOM_BGM.md)).

### Phase 1.5 (`v1.2.0`–`v1.2.1`) — Experimental Lab & Split-Screen Polish *(Released)*
- [x] **Experimental Lab (`v1.2.0`)** — Sandboxed Play hub mode with presets, car/traffic/camera scaling, momentum & turning modifiers, and proportionally scaled hitboxes/shadows/effects/lamps ([`EXPERIMENTAL_LAB.md`](../features/EXPERIMENTAL_LAB.md)).
- [x] **Split-Screen Audio, HUD Blink Fix & `.F3DLC` Format (`v1.2.1`)** — Independent per-player engine/gear-shift/turbo/panned FX audio in split-screen (clashing turn chimes muted), per-slot HUD blink timers, and `.F3DLC` archive format ([`LOCAL_MULTIPLAYER.md`](../features/LOCAL_MULTIPLAYER.md)).

---

## Upcoming Milestones

### Phase 2 (`v1.3.0`–`v1.3.4`) — Open Free Roam, Custom Open-World Maps, Courses, Replay System & QoL Bundle
*Moves map & course creation up front so `.F3DLC` map/course UI, live minimaps, and the `.glb`/`.obj` → `.wpk` 3D pipeline are built cleanly and optimized first.*

- [x] **`v1.3.0` — Open Free Roam + Custom `.F3DLC` Open-World Maps (`WPK2` + `WCL2`) + DLC Filter UI** *(Released)*
  - Unchained stock city Free Roam (no route-pick walls or reverse blocks, instant drive, gradual `0 → 15 km/h` reverse).
  - Custom `.F3DLC` open-world maps (`map.wpk` + `map.wcl` + `manifest.json` + optional `minimap.png`) driven by authentic `phys_rc.c` (`CMachine`) momentum projection with 4-substep `WCL2` ground/ramp/wall collision ([`OPEN_FREEROAM_AND_CUSTOM_MAPS.md`](../features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md)).
  - Arcade `DLC MAPS` card carousel (`MENU_FREEROAM`), filterable `DLC MANAGER` tabs (`ALL` / `BGM` / `MAPS` / `COURSES`) + live reload, `tools/pack_custom_map.py`, and `tools/blender_export_f3map.py`.
- [x] **`v1.3.1` — Fura3DXPlus Lite, Rust Setup GUI, Touch Parity & Switch Stability Fixes** *(Released)*
  - **Fura3DXPlus Lite (`-DFURA_LITE` / `--edition lite`):** 100% vanilla Super3DX+ `v1.2.3` feature set with every platform, graphics and netcode fix; installs side-by-side with Full (Switch Title ID `0100F4A03D000001`, Android `com.furahan.fura3dxplus.lite`, `output/lite/`) ([`EDITIONS.md`](../features/EDITIONS.md)).
  - **Cross-platform Rust Setup GUI (`tools/setup_gui/`):** one-click data conversion & Full/Lite builds, launched by `setup.sh` / `setup.bat` (`--cli` fallback).
  - **Touch parity:** native libnx multi-touch on Switch `deko3d`, tap-to-toggle option rows, DLC Manager scroll/`DEL` pills, `DLC MAPS` carousel chevrons, and tappable bottom-bar BACK.
  - **Switch `deko3d` stability:** `MAX_TEX` 16384 (fixes white textures on large DLC maps / intermittent white UI), deduplicated samplers, deferred texture-ID retirement, `GL_CURRENT_PROGRAM` query (fixes missing HUD route indicator); phantom turn chimes muted on custom maps.
  - **Built-in play-hub disc & title art** (`src/fura_discs_bin.h`) so release builds show custom discs even with an older `menu_extra.bin`.
- [x] **Pre-`v1.3.3` (Unreleased) — NATIVE custom-map physics (Experimental):** the arcade's `CMachine` drives the DLC maps directly. A build-time `rc_fn.h` plus an `RC_ENTRY` hook answer its ground, wall-hit and road-assist calls from `WCL2`, with step-aware hitboxes (kerbs and stairs climbable, ledges and buildings solid). The same override hooks are an alternative to area injection for Tier B tracks ([guide §1a](../features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md)).
- [x] **`v1.3.2` — Free Cam, Lightweight Replay System, Handheld Gallery Photos & QoL Batch 2** *(built and hand-tested on PC and Switch, big test maps included; released 2026-12-19)*
  - [x] **Lightweight Replay System (`src/replay.c`, instant replay):** compact 30 Hz pose recorder (the newest 10 minutes, zero idle overhead when off), watched from the pause menu's `REPLAY` pill (also in NPC Versus): a timeline (`PLAY`/`PAUSE`, `0.5×`/`1×`/`2×`, scrub, from start) and cameras as driven, Free Cam (drone / orbit / follow) and a trackside Cinematic Cam ([`REPLAY_SYSTEM.md`](../features/REPLAY_SYSTEM.md)). **Saved `.f3rep` files and an `OPTION > REPLAYS` browser are deferred** (a file must carry the race's setup: card, car, paint, aero, rivals, time zone).
  - [x] **Free Cam (`src/freecam.c`):** opened from the pause menu (a `FREE CAM` pill under the discs) in single-player races, Full only. The scene starts **frozen** and can be set running (`SCENE: FROZEN / MOVING`).
    - Modes: `DRONE` (free flight with inertia), `ORBIT` (round the car), `FOLLOW` (a drone parented to the car: the combined mode, for watching AUTO).
    - Camera tools: FOV zoom, roll / level, three speed levels, reset behind the car, hide UI.
    - `AUTO` drives the car while the scene runs: the arcade's own smooth pilot (`PILOT`, the post-goal driving) or the versus CPU driver (`CPU`, `src/ai.c`, level selectable, `ACE` by default). Stock roads only, and not in story or 10-in-a-row races. Offered in every single-player mode.
    - The controls use the port's list style (`ui-reference/`). With the UI hidden, a tap at the side or a double tap brings a `SHOW UI` button up.
    - Controls: pad (twin sticks, a drone's two-joystick layout), keyboard + mouse on PC, floating twin-stick touch controls and pills on Switch handheld and Android. Details: [`CAMERA_MODES.md`](../features/CAMERA_MODES.md) §5.
    - Also offered in **NPC Versus** (Versus Battle disc, 1P vs NPC rivals), with AUTO driving seat 0 against the NPC cars.
    - **Photo / video capture** (`src/capture.c`): shutter and record buttons (touch), `START` / `SELECT` (pad), `P` / `R` (keyboard); clean frames (no UI) saved to `<save>/captures/photos|videos`. Video is PC only for now (ffmpeg pipe, PNG-frame fallback). A frozen scene plays music only.
    - [x] Photos also go to the Switch Album and Android's `Pictures/Fura3DXPlus` gallery (video stays PC only). Still to do: hardware tests.
    - The Replay System's playback camera above reuses it.
  - [x] **QoL Batch 2:** `FPS COUNTER: FPS + MS` (frame time), `SPEED UNIT: KM/H / MPH` (the digital speed; the dials keep the arcade's km/h), the camera distance kept per camera (`V` in a race sets it for the camera in use; the option is the default), `BACK UP SAVE` in the options (copies the save files to `backups/`, the last 5 kept) and `REPLAY RECORDING`. Quick Restart is the pause menu's `RESTART`.
- [x] **`v1.3.3` — DLC Courses: Tier A Custom Routes + Tier B Scratch-Built Tracks** *(built, verified on Linux; Switch / Android to test)* ([`CUSTOM_COURSES.md`](../features/CUSTOM_COURSES.md))
  - **Tier A:** `.F3DLC` routes on the stock cities (city, `EAreaId`, start, length, time of day, traffic) from `time attack > course select > DLC COURSES`, run by the arcade's own time attack, with their own times (`dlc_times.txt`) and the stock records untouched.
  - **Tier B:** a `WPK2` + `WCL2` road driven by the NATIVE custom-map physics, plus a manifest `track` of gates: laps, in-order checkpoints, splits against the best lap, a finish panel, best total and best lap kept, pause `RESTART`. (The earlier plan to inject arcade road areas was dropped: the NATIVE physics already drives any mesh with the arcade car.)
  - `tools/pack_custom_course.py`: Tier A manifests, Tier B packs from a `.glb` / `.obj` + `route.json`, and an original procedural sample circuit (`--make-sample`).
  - **Moved to later:** Blender course exporter and per-track sky / fog / lighting (the Kit, `v1.3.5`); a live minimap with the car and gates; CPU rivals and traffic on tracks (later); arcade area injection (research only).

- [x] **`v1.3.5` — Fura DLC Kit (creator tools)** *(Released: CLI, GUI, Rust mesh import, Blender course exporter; [`DLC_KIT.md`](../features/DLC_KIT.md))*
  - **Also in this release:** a live track minimap and per-track sky / fog. Saved replays (`.f3rep`) moved to later.
  - **Decision:** tools, not a full 3D editor. Blender stays the modelling tool (`tools/blender_export_f3map.py`, the planned course exporter); the kit does everything around it. **Language: Rust**, because the repo already ships a Rust `egui` app (`tools/setup_gui/`), one static binary per OS needs no Python / `numpy` / Pillow / Blender to pack, and it cross-builds for Linux and Windows.
  - `tools/dlc_kit/`: a library for the formats (`manifest.json`, `WPK2` `.wpk`, `WCL2` `.wcl`, `.F3DLC` ZIP, minimap), the `f3dlc` CLI (`pack`, `unpack`, `validate`, `new`, `wpk info`, `wpk build`, `wcl build`, `minimap`) and a GUI (pack browser + live validator, manifest form, a 2D top-down editor for spawns / route splines / checkpoints over the minimap, a "test in game" button).
  - The Rust packers must produce byte-identical `WPK2` / `WCL2` to `tools/pack_custom_map.py` (and the `v1.3.3` course packer) before the Python tools become wrappers. Later phases add their pack type to the kit: Story (`v1.7.0`), Cars (`v1.8.0`), BGM builder.
  - Ships as a separate download beside the Setup GUI. Not part of the game, not part of Lite.

---

### Phase 3 (`v1.4.0`) — Fura3DXPlus Mini (old Android devices and TV boxes)

- [x] **Smaller data from the converted copy** (`tools/mini.py`): block-compressed `.wpk` (`WPZ1`, read by `src/render.c`), packed menus and dials, no city buildings or night maps, half-size road, wall and car textures, 64 kbps music, no videos, fewer starter ghosts (see [`EDITIONS.md`](../features/EDITIONS.md)).
- [x] **Own app** (`build.py android --mini`) and corner ribbons on the Lite and Mini icons.
- [x] **Micro** (Lite code, Mini data), Mini / Micro in `setup.py` and the Setup GUI, small APK + data zip for every edition.
- [x] **Tested** (checklist in [`TESTING.md`](../TESTING.md)) and released.

### `v1.4.1` — PlayStation 3 and PSP ports (experimental)

- [x] Micro and Mini on PS3, Micro on PSP, as ISO; every mode run in the emulators ([`PS3_PSP.md`](../platforms/PS3_PSP.md)).
- [x] PSP on a real console (5 to 15 fps in a race).
- [ ] PS3 on a real console.

### `v1.4.2` — upstream Super3DX+ 1.3.2

- [x] Content sync; PS3 / PSP fixes from the first runs on real consoles.
- [x] Web version (experimental): offline modes, versus on one host ([`experimental/web/`](../../experimental/web/README.md)).
- [ ] Checklist W1-W9 in [`TESTING.md`](../TESTING.md) on Switch and Android.

---

### Phase 4 (`v1.5.0`) — CPU Drivers With Real Pace, Spectator

- [x] **Path search** over the 300 m ahead (`src/ai.c`, `src/car.c`): walls, splits, piers, traffic where it will be ([`AI_NPC.md`](../features/AI_NPC.md)).
- [x] **Pace of the 3DX+ ghosts**, every level flat out, the lower ones with weaker cars and more mistakes; attack and defence; the four-quadrant driving style; a level for each CPU, and RANDOM.
- [x] **Spectator mode** for a race of CPUs, with a car to choose ([`CAMERA_MODES.md`](../features/CAMERA_MODES.md) §6).
- [ ] Checklists AI1-AI14 and SP1-SP8 in [`TESTING.md`](../TESTING.md), Switch and Android included.
- **Later:** CPU rivals on DLC maps and tracks (they have no arcade road data), and for story, 10 outrun and Open Roam.

---

### Phase 5 (`v1.6.0`) — Big Lobby VS (8–10 Cars)

- [ ] Expand `net.h` / `vs_host.c` / `tools/vs_server.py` beyond `NET_PLAYERS = 4`. The arcade's link in `phys_rc.c` stays at 4 cabinets, so the other cars need their own drawing, smoothing and collisions beside it.
- **Idea:** spectators in the lobby, with the camera of `v1.5.0`'s spectator mode.

---

### Phase 6 (`v1.7.0`) — Custom Stories & Cutscene Editor
*Exploring and extending the original game's data-driven story and in-engine cutscene systems (`storyinfo.h`, `storycut.h`, `storydemo.h`, `storypre.h`, `rivaldb.h`).*

- [ ] **Original Story & Cutscene System Exploration**
  - Document and expose the arcade's in-engine cutscene choreography (`storydemo.h`, `storypre.h`, `storycut.h`: camera tracks, rival car choreography, lighting/BGM cues, dialogue triggers).
- [ ] **Custom Story Packs (`src/story_dlc.c`, `src/menu.c`, `src/hud.c`)**
  - JSON-defined story campaigns (`story.json`): chapter list, stock or DLC course, time of day, BGM, goal distance, and 1–3 rivals powered by `src/ai.c`.
  - Custom character portraits (PNG) and distance/event-triggered **in-race & pre/post-race dialogue cut-ins** rendered via `hud_ui_*` (no `menu.bin` repacking needed).
  - Story selector ("Original 3DX+ Story" vs. installed DLC Stories) with independent per-pack save progress.
- [ ] **Cutscene Authoring & Editor**
  - Timeline/JSON cutscene format supporting camera keyframes, car spawn/formation cues, dialogue boxes, and BGM transitions — plus an in-game preview / lightweight authoring tool so creators can build and test cutscenes live.

---

### Phase 7 (`v1.8.0`) — Custom Car Integration (DLC Cars & Manufacturers)
*Reuses the battle-tested `.glb`/`.obj` → `.wpk` pipeline from Phase 2.*

- [ ] **Custom Car Asset Pipeline (`tools/pack_custom_car.py`)**
  - Convert standard 3D meshes (`.glb` / `.obj` + textures) into engine-ready `.wpk` car packs with wheel offsets, headlight/taillight/exhaust/neon anchors, paint swatches, and brand/car logo PNGs.
- [ ] **Physics Binding Without Breaking `phys_rc.c`**
  - Each DLC car declares a base `ECarType` for arcade-accurate handling and engine sound, plus `CHitDriver` hitbox/wheel scaling (`STireDimension`) and optional C-level tuning modifiers (HP/torque/grip/turning offsets).
- [ ] **Brand Select & Card Select UI (`src/menu.c`, `src/cardb.h` extension)**
  - Dedicated **DLC / Custom** manufacturer roster (divided by brand/manufacturer just like the original brands) alongside standard brands.
  - Full car card display, paint selection, and save-card persistence (extended save field storing `dlc_car_id`).
  - **Multiplayer Grace:** Peers without a given DLC car automatically render its base `ECarType` stock model so LAN/Online VS stays compatible.

---

### Phase 8 (`v1.9.0`) — Alternative VS Modes
*Experimental party/arcade battle rulesets.*

- [ ] **SP / HP Battle Mode**
  - Configurable VS / 1P-AI / Local Split-Screen ruleset: players start with an SP bar that drains based on lead gap and wall/traffic collisions; first to 0 SP loses.
  - Custom SP gauge HUD (`hud.c`) + synced state in `net.c`.
- [ ] **Power-Up VS Mode (Arcade Combat)**
  - Road-spline pickup orbs rendered in 3D (`render.c`) + HUD inventory slots (`hud.c`): Nitro Boost, Shunt/Projectile, Shock/EMP, Shield, Repair.
  - Implemented as an optional VS ruleset / toggleable `.F3DLC` pack so standard WMMT3DX+ purist VS remains untouched.

---

### Phase 9 (`v2.0.0`+) — Long-Term R&D
*High-complexity architecture expansions.*

- [ ] **Online P2P NAT Traversal**
  - Revisit P2P online NAT traversal (deferred from earlier planning) alongside ZeroTier/LAN.
  - *(The desktop DLC authoring suite that used to be listed here is the `v1.3.5` Fura DLC Kit; it grows a Story / Cutscene editor and a Car packer as those phases land.)*
