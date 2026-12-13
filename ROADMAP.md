# Fura3DXPlus Roadmap

> **Baseline:** Tag `v1.0.0` (engine base synced with upstream Super3DX+ `v1.2.3`, Linux / Nintendo Switch / Android builds working with Local Split-Screen, Tactical AI, and Cross-Platform LAN/ZeroTier Versus).

This roadmap evaluates each proposed feature against Fura3DXPlus's actual engine architecture (`phys_rc.c` statically recompiled i386 physics, `cardb.h` / `minicourse.h` / `story*.h`, `net.h`, `render.c`, and multi-platform Switch/Android/PC targets) and sequences them into realistic milestones.

---

## Feasibility Summary

| Feature | Category | Viability | Primary Technical Constraint |
|---|---|---|---|
| **DLC / Content Pack System** | Core Foundation | **High** | Cross-platform storage paths (`output/dlc/`, `sdmc:/switch/Fura3DXPlus/dlc/`, Android SAF) + safe fallback when a DLC is disabled |
| **Custom Cars (Brands & Card Select)** | Main | **High** | Custom `.wpk` 3D mesh + textures bound to an existing `ECarType` physics base (plus optional C-level tuning modifiers) so `phys_rc.c` stays intact |
| **Custom Routes (Existing Cities + Minimap)** | Main (Tier A) | **Medium–High** | Custom ramp/junction sequences, lighting, cards & minimaps on existing Tokyo/Osaka/Hakone/Nagoya/Fukuoka road networks |
| **Scratch-Built Custom Tracks** | Main (Tier B / R&D) | **Hard** | `phys_rc.c` reads arcade binary road splines & wall collision directly from `phys.img`; requires either a custom spline compiler or a native C road-collision override |
| **Custom Story (Characters & Dialogue)** | Main | **High** | Story mode is already data-driven (`storyinfo.h`, `storycut.h`, `rivaldb.h`); custom JSON chapters + PNG portraits + `hud_ui_*` dialogue + `ai.c` rivals |
| **Custom Cameras (Hood + Dynamic Chase)** | Experimental | **Very High** | `car_state` already exposes world transform, velocity, `cam_view[16]`, and `cam_shake[9]` — quickest standalone win |
| **SP / HP Battle & Blur-Style Power-Ups** | Experimental | **High / Med–High** | Pure C ruleset + HUD + 3D pickup rendering (`render.c`) + custom `net.c` packet extension; works in 1P AI, Local Split-Screen, and 2–4P VS |
| **Big Lobby VS (8–10 Cars)** | Experimental | **Medium** | Arcade cabinet link (`phys_rc.c`) is hardcoded to 4 PCBs (`NET_PLAYERS = 4`); 8–10 cars requires networked ghost/entity interpolation + custom C collision outside the 4-slot link |
| **Switch `deko3d` Backend (`dkgl`)** | Experimental | **High (Dry-Run Verified)** | 31/31 shaders already compile to `58.8 KB` `.dksh` via `uam` (see [`docs/DEKO3D_SWITCH.md`](docs/DEKO3D_SWITCH.md)); needs ~2.5–3k LOC `dkgl.c` + real-hardware validation |

---

## Architecture Decision: Should Local Matching Be a DLC or Built-In?

**Recommendation: Keep Local Matching (Local Split-Screen & LAN/ZeroTier Versus) Built-In as Core Engine Functionality — NOT a DLC.**

1. **Deep Engine Coupling:** Local Split-Screen and LAN/ZeroTier Versus are compiled C engine systems touching `app.c` (`local_race_frame()`), multi-instance `phys_rc.c` switching (`car_multi_sim()`), multi-pad input routing (`app_input_p`/`app_axis_p`/`app_rumble_p`), Switch `hidLaShowControllerSupport`, Android 16-finger tabletop touch, and multi-viewport rendering (`LOCAL_VP[4]`). None of this can be hot-loaded as a data pack.
2. **Zero Overhead When Unused:** Keeping it built-in adds negligible binary size and zero runtime/RAM cost during 1P play.
3. **Multiplayer & UX Friction:** Core multiplayer is a headline feature of Fura3DXPlus across Switch, Android, and PC. Gating it behind a separate DLC creates version-mismatch headaches and unnecessary setup friction.
4. **Clean Core vs. DLC Boundary:**
   - **Core Engine (Always Built-In):** Local Split-Screen, LAN/ZeroTier Versus, AI engine (`ai.c`), Camera modes, Input drivers, Graphics backends (`GLES` / `Vulkan` / `deko3d`), and the DLC Loader/Manager itself.
   - **DLC Packs (Installable / Toggleable / Uninstallable):** Content & optional gameplay extensions — **Custom Car Packs**, **Custom Route/Track Packs**, **Custom Story Packs**, **Optional Party/VS Ruleset Packs** (e.g., Power-Up / SP Battle presets & assets), and custom BGM/UI packs.

---

## Planned Milestones

### Phase 1 (`v1.1.0`) — Experimental Camera Modes & DLC Foundation
*Low-risk, high-impact features plus the core package loader that all content DLCs depend on.*

- [ ] **Custom Camera Modes (`src/car.c`, `src/app.c`, `src/menu.c`)**
  - Add **Hood Cam** (bonnet-mounted view with per-car height/Z anchor and optional subtle shake/FOV scaling).
  - Add **Traditional / Dynamic Chase Cam** (spring-damped yaw/lag trailing the car's velocity vector instead of rigid chassis lock, naturally showing drift angle).
  - Cycle via the existing `VIEW` button (`Bumper` → `Hood` → `Arcade Chase` → `Dynamic Chase`) and expose a default camera setting in Options.
- [ ] **DLC / Content Pack System (`src/dlc.c`, `src/dlc.h`, `src/menu.c`)**
  - Standardized cross-platform pack directory & archive format (`.fura-dlc` zip or unpacked folder):
    - PC: `output/dlc/<pack_id>/`
    - Switch: `sdmc:/switch/Fura3DXPlus/dlc/<pack_id>/`
    - Android: `<app_files>/dlc/<pack_id>/` (with SAF import helper)
  - `manifest.json` schema (`id`, `name`, `author`, `version`, `type`, `min_engine_ver`, `assets`).
  - In-game **DLC Manager** (`draw_optlist()`): inspect installed packs, **Enable / Disable**, and **Uninstall** (with confirmation), persisted in `<save>/dlc_state.json`.
  - Safe fallback handling if a save slot references a car, route, or story from a disabled/uninstalled DLC.

---

### Phase 2 (`v1.2.0`) — Custom Car Integration (DLC Cars & Manufacturers)
*First full content vertical built on the DLC system.*

- [ ] **Custom Car Asset Pipeline (`tools/pack_custom_car.py`)**
  - Convert standard 3D meshes (`.glb` / `.obj` + textures) into engine-ready `.wpk` car packs with wheel offsets, headlight/taillight/exhaust/neon anchors, paint swatches, and brand/car logo PNGs.
- [ ] **Physics Binding Without Breaking `phys_rc.c`**
  - Each DLC car declares a base `ECarType` for arcade-accurate handling, plus optional C-level tuning modifiers (stock HP/torque curve scaling, top-speed/grip/weight offsets).
- [ ] **Brand Select & Card Select UI (`src/menu.c`, `src/cardb.h` extension)**
  - Add a dedicated **DLC / Custom** manufacturer roster (divided by brand/manufacturer just like the original brands) alongside standard brands.
  - Full car card display, paint selection, and save-card persistence (extended save field storing `dlc_car_id`).
  - **Multiplayer Grace:** Peers without a given DLC car automatically render its base `ECarType` stock model so LAN/Online VS stays compatible.

---

### Phase 3 (`v1.3.0`) — Custom Stories & Custom Routes (Tier A)
*Expanding single-player and time-attack replayability via DLC packs.*

- [ ] **Custom Story Packs (`src/story_dlc.c`, `src/menu.c`, `src/hud.c`)**
  - JSON-defined story campaigns (`story.json`): chapter list, route, time of day, BGM, goal distance, and 1–3 rivals powered by `src/ai.c`.
  - Custom character portraits (PNG) and distance/event-triggered **in-race & pre/post-race dialogue cut-ins** rendered via `hud_ui_*` (no `menu.bin` repacking needed).
  - Story selector ("Original 3DX+ Story" vs. installed DLC Stories) with independent per-pack save progress.
  - *(Future discussion: visual Story Maker tool on top of this JSON schema.)*
- [ ] **Custom Route Packs — Tier A (Existing Cities)**
  - Define custom routes on Tokyo, Osaka, Hakone, Nagoya, and Fukuoka (custom start ramp, forced junction sequences, endurance/reverse variations, custom sky/lighting/traffic density).
  - Dedicated **DLC Routes** card list in Course Select with a **live route minimap** rendered directly on the menu (2D spline trace / animated highlight or custom miniature `.wpk`).

---

### Phase 4 (`v1.4.0`) — Alternative VS Modes & Switch `deko3d` Backend
*Experimental gameplay modes and native Switch GPU performance.*

- [ ] **SP / HP Battle Mode (Tokyo Xtreme Racer–Style)**
  - Configurable VS / 1P-AI / Local Split-Screen ruleset: players start with an SP bar that drains based on lead gap and wall/traffic collisions; first to 0 SP loses.
  - Custom SP gauge HUD (`hud.c`) + synced state in `net.c`.
- [ ] **Power-Up VS Mode (Blur-Style Arcade Combat)**
  - Road-spline pickup orbs rendered in 3D (`render.c`) + HUD inventory slots (`hud.c`): e.g., Nitro Boost, Shunt/Projectile, Shock/EMP, Shield, Repair.
  - Implemented as an optional VS ruleset / toggleable DLC pack so standard WMMT3DX+ purist VS remains untouched.
- [ ] **Switch `deko3d` Graphics Backend (`dkgl`)**
  - Implement `platform/switch/dkgl.c` + `tools/vkglsl.py --dksh` as opt-in `USE_DEKO3D=1` per [`docs/DEKO3D_SWITCH.md`](docs/DEKO3D_SWITCH.md).
  - Cuts ~10 MB of Mesa from `Fura3DXPlus.nro`, precompiles all 31 shader programs (`58.8 KB`), and reduces CPU draw overhead for 3P/4P split-screen and docked 1080p.
  - Promote to default Switch backend once verified on real Switch hardware (1P, 4P split-screen, docked/handheld hot-swap, `swkbd` / controller applets).

---

### Phase 5 (`v2.0.0`+) — Long-Term R&D
*High-complexity architecture expansions.*

- [ ] **Big Lobby VS (8–10 Cars Simultaneously)**
  - Expand `net.h` / `vs_host.c` / `tools/vs_server.py` beyond `NET_PLAYERS = 4` to `8–10`.
  - Decouple networked opponent rendering & collision from `phys_rc.c`'s 4-PCB cabinet link using interpolated network entities + custom C collision (`collide.c`), with LOD/draw-budget tuning for Switch & Android.
- [ ] **Scratch-Built Custom Tracks — Tier B (Custom Geometry & Collision)**
  - Research and build either a `phys.img` binary spline/wall compiler or a native C road-surface/wall-collision override in `car.c` / `collide.c` to support completely original tracks (e.g., custom touge or circuits) with full `minicourse` preview cards.
- [ ] **Visual Story / DLC Maker & Online P2P NAT Traversal**
  - Optional desktop GUI/CLI authoring tool for Custom Story & Car DLCs.
  - Revisit P2P online NAT traversal (deferred from earlier planning) if needed alongside ZeroTier/LAN.
