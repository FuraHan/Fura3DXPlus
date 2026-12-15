# Fura3DXPlus Roadmap

> **Current Release:** `v1.2.1` (engine base synced with upstream Super3DX+ `v1.2.3`; Linux / Windows / macOS / Nintendo Switch `deko3d` / Android `arm64-v8a` builds with Local Split-Screen + per-player audio, Tactical AI, Cross-Platform LAN/ZeroTier Versus, 8 Camera Modes + Stationary Cinematic Cam, `.F3DLC` DLC Manager, Custom/DLC Multi-Format BGM, and **Experimental Lab**).

This roadmap evaluates each proposed feature against Fura3DXPlus's actual engine architecture (`phys_rc.c` statically recompiled i386 physics, `cardb.h` / `minicourse.h` / `story*.h`, `net.h`, `render.c`, and multi-platform Switch/Android/PC targets) and sequences them into realistic milestones.

---

## Feasibility Summary

| Feature | Category | Viability | Primary Technical Constraint |
|---|---|---|---|
| **DLC / Content Pack System** | Core Foundation | **Done (`v1.1.0` / `.F3DLC` in `v1.2.1`)** | `.F3DLC` ZIP + unpacked folder loader, `DLC MANAGER` UI, PC native file picker, Custom Music & multi-track DLC BGM with native `.ogg`/`.flac`/`.mp3`/`.wav` on Switch/Android/PC (see [`DLC_SYSTEM.md`](docs/features/DLC_SYSTEM.md) & [`CUSTOM_BGM.md`](docs/features/CUSTOM_BGM.md)) |
| **Custom Cameras & Cinematic Cam** | Experimental | **Done (`v1.1.0`–`v1.1.1`)** | 8 camera modes (`Arcade Chase`, `Dynamic Chase`, `Action`, `Mounted`, `Drift`, `Drone`, adaptive `Hood + mirror`, `Bumper`), global `CAMERA DISTANCE` (`V`), and 4-angle `Stationary Cinematic Cam` across 1P & 4P split-screen (see [`CAMERA_MODES.md`](docs/features/CAMERA_MODES.md)) |
| **Switch `deko3d` Backend (`dkgl`)** | Experimental | **Done (Default Backend)** | Hardware-verified: **7.7× faster 1P draw** (`1.7 ms`), **locked 60 FPS in 4P split-screen** (`59.8 FPS` 1% low vs. `30–42 FPS` Mesa), **-5.1 MB** NRO (see [`DEKO3D_SWITCH.md`](docs/platforms/DEKO3D_SWITCH.md)) |
| **Experimental Lab (Physics & Scale)** | Experimental | **Done (`v1.2.0`)** | Sandboxed Play hub mode with presets, car/traffic/camera scaling, momentum & turning modifiers, scaled hitboxes/shadows/effects/lamps (see [`EXPERIMENTAL_LAB.md`](docs/features/EXPERIMENTAL_LAB.md)) |
| **Custom Cars (Brands & Card Select)** | Main | **High** | Custom `.wpk` 3D mesh + textures bound to an existing `ECarType` physics base (plus optional C-level tuning modifiers) so `phys_rc.c` stays intact |
| **Custom Routes (Existing Cities + Minimap)** | Main (Tier A) | **Medium–High** | Custom ramp/junction sequences, lighting, cards & minimaps on existing Tokyo/Osaka/Hakone/Nagoya/Fukuoka road networks |
| **Scratch-Built Custom Tracks** | Main (Tier B / R&D) | **Hard** | `phys_rc.c` reads arcade binary road splines & wall collision directly from `phys.img`; requires either a custom spline compiler or a native C road-collision override |
| **Custom Story (Characters & Dialogue)** | Main | **High** | Story mode is already data-driven (`storyinfo.h`, `storycut.h`, `rivaldb.h`); custom JSON chapters + PNG portraits + `hud_ui_*` dialogue + `ai.c` rivals |
| **SP / HP Battle & Blur-Style Power-Ups** | Experimental | **High / Med–High** | Pure C ruleset + HUD + 3D pickup rendering (`render.c`) + custom `net.c` packet extension; works in 1P AI, Local Split-Screen, and 2–4P VS |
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
- [x] **Switch `deko3d` Graphics Backend (`dkgl`)** — Default Switch backend (`USE_DEKO3D ?= 1`, `--mesa` fallback), 51/51 precompiled `.dksh` shaders, locked 60 FPS in 4P split-screen ([`DEKO3D_SWITCH.md`](docs/platforms/DEKO3D_SWITCH.md)).
- [x] **8 Camera Modes + Stationary Cinematic Cam** — `Dynamic Chase`, `Action`, `Mounted`, `Drift`, `FPV Drone`, adaptive `Hood + mirror`, global `CAMERA DISTANCE` (`V`), and 4-angle `Stationary Cinematic Cam` ([`CAMERA_MODES.md`](docs/features/CAMERA_MODES.md)).
- [x] **DLC System & Multi-Format Custom BGM** — `.F3DLC` ZIP + unpacked loader, `DLC MANAGER`, PC file picker, `CUSTOM MUSIC` + multi-track BGM DLC packs, native `.ogg`/`.flac`/`.mp3`/`.wav` decoders across Switch/Android/PC ([`DLC_SYSTEM.md`](docs/features/DLC_SYSTEM.md), [`CUSTOM_BGM.md`](docs/features/CUSTOM_BGM.md)).

### Phase 1.5 (`v1.2.0`–`v1.2.1`) — Experimental Lab & Split-Screen Polish *(Released)*
- [x] **Experimental Lab (`v1.2.0`)** — Sandboxed Play hub mode with presets, car/traffic/camera scaling, momentum & turning modifiers, and proportionally scaled hitboxes/shadows/effects/lamps ([`EXPERIMENTAL_LAB.md`](docs/features/EXPERIMENTAL_LAB.md)).
- [x] **Split-Screen Audio, HUD Blink Fix & `.F3DLC` Format (`v1.2.1`)** — Independent per-player engine/gear-shift/turbo/panned FX audio in split-screen (clashing turn chimes muted), per-slot HUD blink timers, and `.F3DLC` archive format ([`LOCAL_MULTIPLAYER.md`](docs/features/LOCAL_MULTIPLAYER.md)).

---

## Upcoming Milestones

### Phase 2 (`v1.3.0`) — Custom Car Integration (DLC Cars & Manufacturers)
*First full 3D content vertical built on the `.F3DLC` system.*

- [ ] **Custom Car Asset Pipeline (`tools/pack_custom_car.py`)**
  - Convert standard 3D meshes (`.glb` / `.obj` + textures) into engine-ready `.wpk` car packs with wheel offsets, headlight/taillight/exhaust/neon anchors, paint swatches, and brand/car logo PNGs.
- [ ] **Physics Binding Without Breaking `phys_rc.c`**
  - Each DLC car declares a base `ECarType` for arcade-accurate handling, plus optional C-level tuning modifiers (stock HP/torque curve scaling, top-speed/grip/weight offsets).
- [ ] **Brand Select & Card Select UI (`src/menu.c`, `src/cardb.h` extension)**
  - Dedicated **DLC / Custom** manufacturer roster (divided by brand/manufacturer just like the original brands) alongside standard brands.
  - Full car card display, paint selection, and save-card persistence (extended save field storing `dlc_car_id`).
  - **Multiplayer Grace:** Peers without a given DLC car automatically render its base `ECarType` stock model so LAN/Online VS stays compatible.

---

### Phase 3 (`v1.4.0`) — Custom Stories & Custom Routes (Tier A)
*Expanding single-player and time-attack replayability via `.F3DLC` packs.*

- [ ] **Custom Story Packs (`src/story_dlc.c`, `src/menu.c`, `src/hud.c`)**
  - JSON-defined story campaigns (`story.json`): chapter list, route, time of day, BGM, goal distance, and 1–3 rivals powered by `src/ai.c`.
  - Custom character portraits (PNG) and distance/event-triggered **in-race & pre/post-race dialogue cut-ins** rendered via `hud_ui_*` (no `menu.bin` repacking needed).
  - Story selector ("Original 3DX+ Story" vs. installed DLC Stories) with independent per-pack save progress.
- [ ] **Custom Route Packs — Tier A (Existing Cities)**
  - Define custom routes on Tokyo, Osaka, Hakone, Nagoya, and Fukuoka (custom start ramp, forced junction sequences, endurance/reverse variations, custom sky/lighting/traffic density).
  - Dedicated **DLC Routes** card list in Course Select with a **live route minimap** rendered directly on the menu.

---

### Phase 4 (`v1.5.0`) — Alternative VS Modes
*Experimental party/arcade battle rulesets.*

- [ ] **SP / HP Battle Mode (Tokyo Xtreme Racer–Style)**
  - Configurable VS / 1P-AI / Local Split-Screen ruleset: players start with an SP bar that drains based on lead gap and wall/traffic collisions; first to 0 SP loses.
  - Custom SP gauge HUD (`hud.c`) + synced state in `net.c`.
- [ ] **Power-Up VS Mode (Blur-Style Arcade Combat)**
  - Road-spline pickup orbs rendered in 3D (`render.c`) + HUD inventory slots (`hud.c`): Nitro Boost, Shunt/Projectile, Shock/EMP, Shield, Repair.
  - Implemented as an optional VS ruleset / toggleable DLC pack so standard WMMT3DX+ purist VS remains untouched.

---

### Phase 5 (`v2.0.0`+) — Long-Term R&D
*High-complexity architecture expansions.*

- [ ] **Big Lobby VS (8–10 Cars Simultaneously)**
  - Expand `net.h` / `vs_host.c` / `tools/vs_server.py` beyond `NET_PLAYERS = 4` to `8–10`, decoupling networked opponent rendering & collision from `phys_rc.c`'s 4-PCB cabinet link.
- [ ] **Scratch-Built Custom Tracks — Tier B (Custom Geometry & Collision)**
  - Research and build either a `phys.img` binary spline/wall compiler or a native C road-surface/wall-collision override in `car.c` / `collide.c`.
- [ ] **Visual Story / DLC Maker & Online P2P NAT Traversal**
  - Optional desktop GUI/CLI authoring tool for Custom Story & Car `.F3DLC` packs.
  - Revisit P2P online NAT traversal (deferred from earlier planning) alongside ZeroTier/LAN.
