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
- **Switch Title ID (NACP):** `0100F4A03D000000` (`PresenceGroupId` / `SaveDataOwnerId` / `LocalCommunicationId0`; `AddOnContentBaseId` = `0100F4A03D001000`)
- **Switch Icon:** Default tracked `platform/switch/icon.jpg` is trademark-free black `"FDX"` on white; optional user custom icons are stored gitignored in `output/switch/custom_icon.jpg` via `setup.py --icon <image|default>` or `build.py switch --icon <image|default>`. Both must stay **256×256, 8-bit RGB, non-progressive baseline JFIF JPEG** (< 128 KB) for Horizon OS & Sphaira forwarder compatibility.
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
| `docs/` | Developer & fork porting guides (index: [`docs/README.md`](docs/README.md)) — **`docs/features/`** (`LITE_EDITION_AND_SETUP_GUI.md`, `OPEN_FREEROAM_AND_CUSTOM_MAPS.md`, `LOCAL_MULTIPLAYER.md`, `EXPERIMENTAL_LAB.md`, `CAMERA_MODES.md`, `DLC_SYSTEM.md`, `CUSTOM_BGM.md`, `AI_NPC.md`, `CROSSPLATFORM_NET.md`), **`docs/platforms/`** (`UNIFIED_SETUP.md`, `SWITCH.md`, `DEKO3D_SWITCH.md`, `ANDROID.md`), **`docs/dev/`** (`UI_REFERENCE.md`, `OPTIMIZATION.md`), **`docs/fura/`** (`ROADMAP.md`), and upstream **`docs/`** references (`ARCHITECTURE.md`, `TESTING.md`, `BUILDING.md`, …). |
| `ui-reference/` | Captured 1280×720 UI screenshots (`screenshots/`) + JSON catalogs (`catalog/menu_screens.json`, `ui_design_tokens.json`, `menu_animations.json`). |

**Editions:** one tree builds **Full** (default) and **Lite** (`-DFURA_LITE`; `build.py --lite`, or `setup.py --edition lite`: 100% vanilla Super3DX+ feature set, staged to `output/lite/`, Switch Title ID `0100F4A03D000001`). Any Fura-only feature must be compiled out of Lite (`#ifndef FURA_LITE`); `ai.c`, `dlc.c` and `collide.c` are not built for Lite (inline stubs live in their headers).

**Agent entry points:** `AGENTS.md` (this file, the shared rules) and [`HANDOVER.md`](HANDOVER.md) (project state, invariants and open items; per-session entries in [`docs/fura/SESSION_LOG.md`](docs/fura/SESSION_LOG.md)). [`CLAUDE.md`](CLAUDE.md) and [`GEMINI.md`](GEMINI.md) are thin agent-specific wrappers around them.

### Task → read these docs (don't read all of `docs/`)

| Task | Read first |
|---|---|
| Menus / UI / touch | [`docs/dev/UI_REFERENCE.md`](docs/dev/UI_REFERENCE.md), [`ui-reference/README.md`](ui-reference/README.md) |
| Switch frontend / rendering | [`docs/platforms/SWITCH.md`](docs/platforms/SWITCH.md), [`docs/platforms/DEKO3D_SWITCH.md`](docs/platforms/DEKO3D_SWITCH.md) |
| Android | [`docs/platforms/ANDROID.md`](docs/platforms/ANDROID.md) |
| Build / setup / output layout | [`docs/platforms/UNIFIED_SETUP.md`](docs/platforms/UNIFIED_SETUP.md), [`docs/BUILDING.md`](docs/BUILDING.md) |
| Lite edition / Setup GUI | [`docs/features/LITE_EDITION_AND_SETUP_GUI.md`](docs/features/LITE_EDITION_AND_SETUP_GUI.md) |
| Versus / LAN / online | [`docs/features/CROSSPLATFORM_NET.md`](docs/features/CROSSPLATFORM_NET.md), [`docs/VERSUS.md`](docs/VERSUS.md) |
| Split-screen / input | [`docs/features/LOCAL_MULTIPLAYER.md`](docs/features/LOCAL_MULTIPLAYER.md), [`docs/INPUT.md`](docs/INPUT.md) |
| Free roam / custom maps / DLC | [`docs/features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md`](docs/features/OPEN_FREEROAM_AND_CUSTOM_MAPS.md), [`docs/features/DLC_SYSTEM.md`](docs/features/DLC_SYSTEM.md) |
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

### Headless Linux UI Screenshot Testing (No Window Popups)
```bash
SDL_VIDEODRIVER=offscreen \
MT3DX_AUTOSTART=1 \
MT3DX_GOTO=<MENU_ENUM_ID> \
MT3DX_SHOT=16 \
MT3DX_SHOT_DIR=/tmp/shots \
MT3DX_AUTOQUIT=18 \
./output/linux/Fura3DXPlus output/data --save /tmp/test_save --size 1280x720
```
- Use `MT3DX_SCRIPT="<screen>:<@ACTION|x,y>[+];..."` for multi-step UI navigation (`@LEFT`, `@RIGHT`, `@UP`, `@DOWN`, `@OK`, `@BACK`, `@VIEW`, `@PAUSE`).
- Always use a temporary copy of `output/save/` during automated tests so real user saves aren't modified.

### Nintendo Switch `.nro` Build
```bash
python3 build.py switch
```
- Compiles `platform/switch/Fura3DXPlus.nro` and stages `output/switch/Fura3DXPlus/Fura3DXPlus.nro` (without duplicating `output/data/`).
- Uses the portable devkitPro toolchain in `platform/switch/.devkitpro/` (if `DEVKITPRO` is not set in env).
- **Important:** Always keep `Fura3DXPlus.nro` and `output/data/phys.img` from the same `gensrc` build, or races will crash with `rc: bad address`.
- If the workspace folder path ever changes, delete stale `.d` dependency files (`rm -rf platform/switch/build`) before rebuilding.

---

## Multi-Platform Adaptation Rules (PC vs Handheld / Console / Future Platforms)

Whenever adding or changing menus, controls, multiplayer, or rendering, **adapt cleanly across PC, handheld/console (Switch), and future platforms** using capability flags in `app.h` (never hardcode PC-only assumptions like keyboards in shared `src/`):

1. **Input Capability Flags (`app_pad_only`, `app_pad_pair_row`):**
   - **PC (`platform/sdl2/main_sdl.c`):** Supports keyboard + multi-pad (`KB + PAD`, `KB ONLY`, `PAD ONLY`).
   - **Handheld / Console (`platform/switch/main_switch.c` and future console ports):** Must call `app_pad_only(1)` so Local Multi locks P1 to Pad 1, hides PC-only `P1 INPUT` keyboard rows, and maps physical controller slots `0..3` directly to `1P..4P` via `app_input_p` / `app_axis_p` / `app_rumble_p`.
   - **Native Controller Pairing:** Platforms with a system controller pairing/grip-order UI (e.g., Switch `hidLaShowControllerSupport`) call `app_pad_pair_row(1)` and poll `app_pad_pair_req(&min, &max)` on the main thread; this exposes `PAIR CONTROLLERS` in both **Local Multiplayer Setup** and **Options**.
2. **Always-Available Pause (Including Full-CPU Mode):**
   - `1P` / controller `START` (`+`) and keyboard `P` must ALWAYS be able to pause Local Multi races (even when `humans == 0` / Full-CPU) and navigate the Pause menu (`CONTINUE` / `RESTART` / `NEW RACE` / `EXIT`).
3. **Platform-Aware Split-Screen Pacing & Diagnostics:**
   - Never assume 16.7 ms locked desktop performance or fast NVMe log writes in multi-viewport Local Multi. Use the drift-free clamped fractional accumulator in `local_race_frame()`, guard single-instance network/camera debug loggers (`car_multi_sim()`) so they never collide across sims or stall SD-card I/O, and scale split-screen draw range appropriately on constrained handheld GPUs (`#ifdef __SWITCH__`).

---

## UI & Custom Menu Guidelines

Before adding or editing any menu, read **[`docs/dev/UI_REFERENCE.md`](docs/dev/UI_REFERENCE.md)** and check **[`ui-reference/`](ui-reference/)**:

1. **Prefer `draw_optlist()` (`orow`)** for settings, toggles, sliders (`OK_PCT`), named presets (`OK_STEP`), and sub-menu hubs (`OK_SUB`) — gives instant controller/touch/mouse parity and consistent visuals.
2. **Use `draw_selmenu()` (`SELMENU_*`)** for 2/3/4-disc arcade-style selector hubs (custom discs can be baked in `tools/extrapack.py` or rendered with vector fallback).
3. **Use `hud_ui_begin()` … `hud_ui_end()`** for freeform custom screens (`hud_ui_rect`, `hud_ui_rrect`, `hud_ui_srrect`, `hud_ui_tri`, `hud_ui_button`, `hud_ui_text`).
4. **Coordinate spaces:** `anm_*` uses `640×480`; `hud_ui_*` and `menu_touch` use `1024×768` (`k = 1.6f`). Keep interactive controls inside the central `4:3` safe area so `16:9` Switch and `4:3` displays both work cleanly.
5. **Input abstraction:** Always consume `menu_in` (`dx`, `dy`, `ok`, `back`, `view`, `select`, `tab`) rather than raw SDL keys/buttons so Switch, keyboard, gamepad, and touch all work automatically.

---

## Nintendo Switch Engineering Rules

- **Avoid unnecessary `OpenFile` failures:** Horizon OS / Ryujinx logs `ServiceFs OpenFile failed (202)` on missing files. Always check `stat()` before probing optional files (already guarded in `__wrap_fopen`, `file_exists`, `ao_open`).
- **Random numbers:** Use libnx `randomGet()` under `#ifdef __SWITCH__` (never `/dev/urandom`).
- **Forwarder safety (`main_switch.c`):** Strip quotes on `argv[0]`, ignore empty or `.nro` positional arguments in `argv[1+]`, and fall back to `sdmc:/switch/Fura3DXPlus/` (never fall back to `super3dx*` folders).
- **8 MB main thread stack:** Keep `u32 __nx_main_thread_stack_size = 8 * 1024 * 1024;` for `phys_rc.c`.
- **Save safety:** Keep `__wrap_rename` (removes target before rename to avoid Horizon OS `EEXIST`) and `recover_stranded_tmp_saves`.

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

- At the start of every session read **[`HANDOVER.md`](HANDOVER.md)**.
- Before finishing any session that changes code, tools, data formats or docs, **update `HANDOVER.md`** (update invariants / open items here, and add a new entry at the top of `docs/fura/SESSION_LOG.md`). Never record copyrighted data or private paths.
- If you delegate to another agent, tell it to follow this same rule.
