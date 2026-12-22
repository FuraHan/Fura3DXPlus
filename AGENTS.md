# Fura3DXPlus — Agent & Developer Guide

**Fura3DXPlus** is a custom Nintendo Switch (and Linux/PC) fork of *Wangan Midnight Maximum Tune 3DX+* derived from **Super3DX+ v1.1.2**, **Super3DXPlus-NX**, and **Re3DX+** (MIT licensed source code; user supplies their own legal arcade dump).

---

## Project Identity & Key Metadata

- **Name:** `Fura3DXPlus`
- **Author:** `FuraHan`
- **Switch NRO Target:** `platform/switch/Fura3DXPlus.nro` (staged to `output/switch/Fura3DXPlus/Fura3DXPlus.nro`)
- **Shared Output Layout (`output/`, gitignored):**
  - `output/data/` — SINGLE shared converted game data (never duplicated inside platform folders!)
  - `output/save/` — Shared desktop save folder
  - `output/linux/`, `output/windows/`, `output/macos/`, `output/switch/Fura3DXPlus/`, `output/android/` — Per-platform binaries, APKs & launchers referencing `output/data/`
- **Switch Title ID / icon spec:** see [`docs/platforms/SWITCH.md`](docs/platforms/SWITCH.md) §6. Icon must stay 256×256 baseline JFIF JPEG, < 128 KB.
- **SD Card Path:** `sdmc:/switch/Fura3DXPlus/` (isolated from legacy `super3dx*` directories).

---

## Repository Map

| Path | Purpose |
|---|---|
| `src/` | Platform-neutral C engine: `app.c`, `menu.c` / `menu.h` (every menu screen: the `MENU_*` screen enum), `hud.c` / `hud.h` (HUD + `hud_ui_*` primitives), `anm.c` / `anm.h` (2D `.anm` sprite player), `render.c`, `car.c`, `net.c`, `sound.c`, etc. |
| `src/phys/` | Statically recompiled i386 arcade physics (`phys_rc.c`, `rc_addr.h`, `rc_fn.h` generated from dump — never commit). `rc_fn.h` + `RC_ENTRY` let `src/cmapphys.c` override a few functions (custom-map NATIVE physics). |
| `platform/switch/` | Nintendo Switch frontend (`main_switch.c`), POSIX/GLES shims (`nxport.h`), `Makefile`, `build_switch.py`, `icon.jpg`, portable `.devkitpro/`. |
| `platform/android/` | Android `arm64-v8a` frontend (`main_android.c`, `MainActivity.java`), Vulkan-over-GLES translator (`vkgl.c`), APK builder (`build_apk.py`, `AndroidManifest.xml`). |
| `platform/sdl2/` | Desktop Linux/Windows/macOS SDL2 frontend (`main_sdl.c`), BGM, movie, wheel helpers. |
| `tools/` | Asset converters (`menupack.py`, `extrapack.py`), physics recompiler (`recomp/`), setup scripts (`setup_switch.py`). |
| `scripts/` | Fura convenience shortcuts (`setup-switch.sh` / `.bat`: Switch-only build via `setup.sh`). |
| `tools/setup_gui/` | Rust `eframe`/`egui` one-click Setup GUI (`Fura3DXPlus-Setup`), launched by `setup.sh` / `setup.bat` (`--cli` for the text menu). |
| `test/` | Desktop C test programs (physics sweep, story/rival/versus tests, `hudshot`/`menushot` stub-GL screenshots); see [`docs/TESTING.md`](docs/TESTING.md). |
| `docs/` | Developer & fork guides: `features/`, `platforms/`, `dev/`, `fura/` plus upstream references. Index: [`docs/README.md`](docs/README.md). |
| `ui-reference/` | Captured 1280×720 UI screenshots (`screenshots/`) + JSON catalogs (`catalog/menu_screens.json`, `ui_design_tokens.json`, `menu_animations.json`). |

**Editions:** one tree builds **Full** (default) and **Lite** (`-DFURA_LITE`; `build.py --lite`, or `setup.py --edition lite`: 100% vanilla Super3DX+ feature set, staged to `output/lite/`, Switch Title ID `0100F4A03D000001`). Any Fura-only feature must be compiled out of Lite (`#ifndef FURA_LITE`); `ai.c`, `dlc.c` and `collide.c` are not built for Lite (inline stubs live in their headers). **Mini** (`build.py android --mini`) is Full's code and **Micro** (`--micro`) is Lite's, each with its own app id and a smaller data copy made by `tools/mini.py` (both Android only; `setup.py --edition mini|micro`).

**Agent entry points:** `AGENTS.md` (this file, the shared rules) and `HANDOVER.md` (project state and open items; per-session entries in `docs/fura/SESSION_LOG.md`; both local, not in git). [`CLAUDE.md`](CLAUDE.md) and [`GEMINI.md`](GEMINI.md) are thin agent-specific wrappers around them.

### Task → read these docs (don't read all of `docs/`)

| Task | Read first |
|---|---|
| Menus / UI / touch | [`docs/dev/UI_REFERENCE.md`](docs/dev/UI_REFERENCE.md), [`ui-reference/README.md`](ui-reference/README.md) |
| Switch frontend / rendering | [`docs/platforms/SWITCH.md`](docs/platforms/SWITCH.md), [`docs/platforms/DEKO3D_SWITCH.md`](docs/platforms/DEKO3D_SWITCH.md) |
| Android | [`docs/platforms/ANDROID.md`](docs/platforms/ANDROID.md) |
| Build / setup / output layout | [`docs/platforms/UNIFIED_SETUP.md`](docs/platforms/UNIFIED_SETUP.md), [`docs/BUILDING.md`](docs/BUILDING.md) |
| Editions (Lite, Mini, Micro) / Setup GUI / data size / icon ribbons | [`docs/features/EDITIONS.md`](docs/features/EDITIONS.md) |
| Versus / LAN / online | [`docs/features/CROSSPLATFORM_NET.md`](docs/features/CROSSPLATFORM_NET.md), [`docs/VERSUS.md`](docs/VERSUS.md) |
| Binding a key / button / menu action | [`docs/dev/BUTTON_MAP.md`](docs/dev/BUTTON_MAP.md) (what is already used; add the new use there) |
| Platform adaptation (PC vs handheld, pause, pacing) | [`docs/dev/MULTIPLATFORM_RULES.md`](docs/dev/MULTIPLATFORM_RULES.md) |
| Split-screen / input | [`docs/features/LOCAL_MULTIPLAYER.md`](docs/features/LOCAL_MULTIPLAYER.md), [`docs/INPUT.md`](docs/INPUT.md) |
| Free roam / custom maps / DLC | [`docs/features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md`](docs/features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md), [`docs/features/DLC_SYSTEM.md`](docs/features/DLC_SYSTEM.md), planned creator tools: [`docs/features/DLC_KIT.md`](docs/features/DLC_KIT.md) |
| DLC courses (custom routes, tracks) | [`docs/features/CUSTOM_COURSES.md`](docs/features/CUSTOM_COURSES.md) |
| Camera modes / Free Cam | [`docs/features/CAMERA_MODES.md`](docs/features/CAMERA_MODES.md) |
| Replay | [`docs/features/REPLAY_SYSTEM.md`](docs/features/REPLAY_SYSTEM.md) |
| Physics / recompiler / game builds | [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md); overriding recompiled functions: [`OPEN_FREEROAM_AND_CUSTOM_MAPS.md`](docs/features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md) §1a |
| Testing hooks (`MT3DX_*`) | [`docs/TESTING.md`](docs/TESTING.md) |
| Performance work | [`docs/dev/OPTIMIZATION.md`](docs/dev/OPTIMIZATION.md) |
| Roadmap / version history | [`docs/fura/ROADMAP.md`](docs/fura/ROADMAP.md), [`CHANGELOG_FURA.md`](CHANGELOG_FURA.md) |

### Large / generated files (never read whole)
`src/phys/phys_rc.c` (18 MB recompiled code), `platform/switch/dkgl_dksh.c` and `src/fura_discs_bin.h` (generated byte arrays), `src/*db.h` / `src/story*.h` / `src/spriteids.h` (generated tables), `tools/setup_gui/Cargo.lock`. The hand-written `src/menu.c` (~15k lines) and `src/app.c` (~10k) should be searched first, then read in ranges.

---

## Build & Verification Commands

### Unified Setup (Linux / Windows / macOS / Switch)
```bash
./setup.sh                                            # Interactive menu: Data only / Build platform(s) only / Both / Tools
python3 setup.py --mode build --platforms linux,switch # Fast rebuild of Linux + Switch reusing output/data/
python3 setup.py --mode data <arcade_dump>            # Convert/update shared output/data/ only
```
On Windows, double-click `setup.bat` (same unified menu & CLI).

### Linux Build (Fast UI / Feature Iteration)
```bash
python3 build.py exe --target linux && python3 build.py package --target linux
```
Produces `output/linux/Fura3DXPlus` (incremental compiles take ~2 seconds when `phys_rc.o` is cached).

### Headless screenshots
Recipe and `MT3DX_*` hooks: [`docs/TESTING.md`](docs/TESTING.md). Always use a temp copy of `output/save/`, never the real save.

### Nintendo Switch `.nro` Build
`python3 build.py switch` (details: [`docs/platforms/SWITCH.md`](docs/platforms/SWITCH.md) §3). Keep `Fura3DXPlus.nro` and `output/data/phys.img` from the same `gensrc`, or you get `rc: bad address`.

---

## Multi-Platform Adaptation Rules

Full rules: [`docs/dev/MULTIPLATFORM_RULES.md`](docs/dev/MULTIPLATFORM_RULES.md). When touching menus, controls, multiplayer or rendering:
- Use the `app.h` capability flags (`app_pad_only`, `app_pad_pair_row`). Never hardcode PC-only assumptions (keyboard) in shared `src/`.
- `1P` / `START` / `P` must always be able to pause Local Multi, even in Full-CPU mode.
- Never assume 16.7 ms frames or fast log writes; Switch handheld GPUs need a reduced split-screen draw range (`#ifdef __SWITCH__`).

---

## UI & Custom Menu Guidelines

Before adding or editing a menu, **or any on-screen UI (overlays, pills, buttons, HUD additions)**, read [`docs/dev/UI_REFERENCE.md`](docs/dev/UI_REFERENCE.md) and check [`ui-reference/`](ui-reference/). Follow its palette, typography and list style (dark translucent strips, brown chip + orange underline for on, orange accent bar for the chosen row, white outlined text, `1.7` px footer notes), not ad hoc colours or rounded boxes.
- Prefer `draw_optlist()` for settings/toggles/sliders and `draw_selmenu()` for 2/3/4-disc hubs; use `hud_ui_begin()` … `hud_ui_end()` only for freeform screens.
- Coordinate spaces: `anm_*` 640×480; `hud_ui_*` and `menu_touch` 1024×768. Keep controls in the central 4:3 safe area.
- Consume `menu_in`, never raw SDL keys/buttons. Every custom button needs a touch hitbox.

---

## Nintendo Switch Engineering Rules

Full table: [`docs/platforms/SWITCH.md`](docs/platforms/SWITCH.md) §7.
- Keep the 8 MB main-thread stack (`__nx_main_thread_stack_size`) for `phys_rc.c`.
- Keep `__wrap_rename` and `recover_stranded_tmp_saves` (save safety); `stat()` before probing optional files; `randomGet()` for RNG.
- Forwarder safety in `main_switch.c`: never fall back to `super3dx*` folders; default to `sdmc:/switch/Fura3DXPlus/`.

---

## Test Checklist Rule

Every new feature adds its manual-test entries (a numbered step and the expected output, with the platform it needs) to the "Manual checklist" in [`docs/TESTING.md`](docs/TESTING.md), and lists them in the session reply.

NPC Versus counts as a single-player mode: a single-player feature must also be offered there (`freecam_local_ok()`, seat 0).

---

## Feature Documentation Rule (Fork-Portable Guides)

Whenever a new feature or subsystem **works** — or when a feature is researched and verified to be **theoretically possible** (e.g., an architecture/feasibility design worth preserving for future work or other Super3DX+ forks) — **create or update its own dedicated Markdown guide under `docs/`**:

- Keep each feature in its own focused file under `docs/features/` (e.g., `docs/features/LOCAL_MULTIPLAYER.md`, `docs/features/CAMERA_MODES.md`, `docs/features/DLC_SYSTEM.md`) and platform guides under `docs/platforms/` rather than burying unrelated systems inside a single giant doc.
- Document architecture, key files & symbols, platform invariants, drop-in fork porting steps, and verification commands (and clearly label status as **Implemented & Verified** vs. **Theoretical / Planned** when documenting a researched design).
- Always use **repo-relative links** inside `docs/*.md` and cross-link every new guide from `README.md`, `AGENTS.md`, and `docs/ARCHITECTURE.md`.

---

## Copyright & Hygiene Rules

Never commit copyrighted arcade data or build artifacts:
- `output/`, `data/`, `Super3DXPlus-*/`, `Fura3DXPlus-*/`, `output-switch/`, `build/`, `.super3dx/`, `*.nro`, `*.elf`, `*.nacp`
- Generated game-derived sources: `src/*db.h`, `src/spriteids.h`, `src/story*.h`, `src/phys/phys_rc.c`, `src/phys/rc_addr.h`, `src/phys/rc_fn.h`
- Keep `LICENSE` and `NOTICE.md` intact with upstream attributions to Super3DX+ (`smolderyguest`), Super3DXPlus-NX (`Holymagi`), and Re3DX+ (`Allannn-sudo`).

---

## Handover Note Rule (mandatory for every agent)

`HANDOVER.md` and `docs/fura/SESSION_LOG.md` are **local, not in git** (both are in `.gitignore`). On a fresh clone they are missing: create them.

- At the start of every session read `HANDOVER.md`, if it exists.
- Before finishing any session that changes code, tools, data formats or docs, **update `HANDOVER.md`** (project state and open items) and add a new entry at the top of `docs/fura/SESSION_LOG.md`. A new hard invariant goes in this file, under "Hard invariants". Never record copyrighted data or private paths.
- If you delegate to another agent, tell it to follow this same rule.

---

## Hard invariants (easy to break)
- Upstream sync is a content sync (unrelated histories): last synced upstream commit `e0aa3bc` (`v1.3.1`). Next time diff from that commit. Upstream's tag names clash with ours: always `git fetch upstream --no-tags`.
- Fura sprite ids in `menu_extra.bin` are `EX_DISC+30..33` and `EX_TITLE+60..63` (upstream uses the lower ones).
- STUN / TURN / punch packets go only on the main host socket `H.fd`, never `H.zt_fd`.
- `output/` is gitignored and is the single shared data/binary tree. Do not commit `output/`, third-party game assets (test maps stay private), `src/*db.h`, `src/spriteids.h`, `src/phys/phys_rc.c`, `*.nro`, `*.apk`.
- `phys.img` and the binary must come from the same `gensrc` build (else `rc: bad address`).
- Switch: touch comes from libnx (`main_switch.c`, `WMMT_DK`); renderer is `platform/switch/dkgl.c` (deko3d GLES2 shim). Descriptor limits: `MAX_TEX 16384`, `MAX_SAMPLERS 256` (deduplicated, `dk_tex.samp_id`).
- `src/phys/rc_fn.h` is generated (`tools/recomp/mkrcfn.py`, game-derived addresses): never commit. A `phys_rc.o` must be rebuilt when `rc_runtime.h` or `rc_fn.h` change (the build scripts check this), or NATIVE custom-map physics silently does nothing.
- `src/fura_discs_bin.h` is generated (`python3 tools/pack_fura_discs.py --gen-header src/fura_discs_bin.h`) from original PIL art (no arcade content) and tracked. Regenerate if disc/title art changes.
- Menus: use `menu_in`, `draw_optlist`, touch hitboxes must exist for every custom button (see `docs/dev/UI_REFERENCE.md`).
