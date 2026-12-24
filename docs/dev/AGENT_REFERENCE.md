# Agent Reference: details behind `AGENTS.md`

Read only the section your task needs. The rules every task needs are in [`AGENTS.md`](../../AGENTS.md).

## Project identity & output layout

- **Name:** `Fura3DXPlus`
- **Author:** `FuraHan`
- **Switch NRO Target:** `platform/switch/Fura3DXPlus.nro` (staged to `output/switch/Fura3DXPlus/Fura3DXPlus.nro`)
- **Shared Output Layout (`output/`, gitignored):**
  - `output/data/` — SINGLE shared converted game data (never duplicated inside platform folders!)
  - `output/save/` — Shared desktop save folder
  - `output/linux/`, `output/windows/`, `output/macos/`, `output/switch/Fura3DXPlus/`, `output/android/` — Per-platform binaries, APKs & launchers referencing `output/data/`
- **Switch Title ID / icon spec:** see [`docs/platforms/SWITCH.md`](../platforms/SWITCH.md) §6. Icon must stay 256×256 baseline JFIF JPEG, < 128 KB.
- **SD Card Path:** `sdmc:/switch/Fura3DXPlus/` (isolated from legacy `super3dx*` directories).

## Repository map

| Path | Purpose |
|---|---|
| `src/` | Platform-neutral C engine: `app.c`, `menu.c` / `menu.h` (every menu screen: the `MENU_*` screen enum), `hud.c` / `hud.h` (HUD + `hud_ui_*` primitives), `anm.c` / `anm.h` (2D `.anm` sprite player), `render.c`, `car.c`, `net.c`, `sound.c`, etc. |
| `src/phys/` | Statically recompiled i386 arcade physics (`phys_rc.c`, `rc_addr.h`, `rc_fn.h` generated from dump — never commit). `rc_fn.h` + `RC_ENTRY` let `src/cmapphys.c` override a few functions (custom-map NATIVE physics). |
| `platform/switch/` | Nintendo Switch frontend (`main_switch.c`), POSIX/GLES shims (`nxport.h`), `Makefile`, `build_switch.py`, `icon.jpg`, portable `.devkitpro/`. |
| `platform/android/` | Android frontend for `arm64-v8a` and `armeabi-v7a` (`main_android.c`, `MainActivity.java`), GLES-on-Vulkan translator (`vkgl.c`; armv7 builds use OpenGL ES directly), APK builder (`build_apk.py`, `AndroidManifest.xml`). |
| `platform/sdl2/` | Desktop Linux/Windows/macOS SDL2 frontend (`main_sdl.c`), BGM, movie, wheel helpers. |
| `tools/` | Asset converters (`menupack.py`, `extrapack.py`), physics recompiler (`recomp/`), setup scripts (`setup_switch.py`). |
| `scripts/` | Fura convenience shortcuts (`setup-switch.sh` / `.bat`: Switch-only build via `setup.sh`). |
| `tools/setup_gui/` | Rust `eframe`/`egui` one-click Setup GUI (`Fura3DXPlus-Setup`), launched by `setup.sh` / `setup.bat` (`--cli` for the text menu). |
| `test/` | Desktop C test programs (physics sweep, story/rival/versus tests, `hudshot`/`menushot` stub-GL screenshots); see [`docs/TESTING.md`](../TESTING.md). |
| `docs/` | Developer & fork guides: `features/`, `platforms/`, `dev/`, `fura/` plus upstream references. Index: [`docs/README.md`](../README.md). |
| `ui-reference/` | Captured 1280×720 UI screenshots (`screenshots/`) + JSON catalogs (`catalog/menu_screens.json`, `ui_design_tokens.json`, `menu_animations.json`). |
| `experimental/` | The PS3 and PSP ports ([`PS3_PSP.md`](../platforms/PS3_PSP.md)): only their own sources are in git, each named in `.gitignore`. Everything else here is local, and all throwaway or exploratory work goes here. |

**Editions:** one tree builds **Full** (default) and **Lite** (`-DFURA_LITE`; `build.py --lite`, or `setup.py --edition lite`: 100% vanilla Super3DX+ feature set, staged to `output/lite/`, Switch Title ID `0100F4A03D000001`). Any Fura-only feature must be compiled out of Lite (`#ifndef FURA_LITE`); `ai.c`, `dlc.c` and `collide.c` are not built for Lite (inline stubs live in their headers). **Mini** (`build.py android --mini`) is Full's code and **Micro** (`--micro`) is Lite's, each with its own app id and a smaller data copy made by `tools/mini.py` (both Android only; `setup.py --edition mini|micro`).

**Agent entry points:** `AGENTS.md` (the shared rules) and `HANDOVER.md` (project state and open items; per-session entries in `docs/fura/SESSION_LOG.md`; both local, not in git). [`CLAUDE.md`](../../CLAUDE.md) and [`GEMINI.md`](../../GEMINI.md) are thin agent-specific wrappers around them.

## Setup commands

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

## UI

Before adding or editing a menu, **or any on-screen UI (overlays, pills, buttons, HUD additions)**, read [`docs/dev/UI_REFERENCE.md`](UI_REFERENCE.md) and check [`ui-reference/`](../../ui-reference/). Follow its palette, typography and list style (dark translucent strips, brown chip + orange underline for on, orange accent bar for the chosen row, white outlined text, `1.7` px footer notes), not ad hoc colours or rounded boxes.
- Prefer `draw_optlist()` for settings/toggles/sliders and `draw_selmenu()` for 2/3/4-disc hubs; use `hud_ui_begin()` … `hud_ui_end()` only for freeform screens.
- Coordinate spaces: `anm_*` 640×480; `hud_ui_*` and `menu_touch` 1024×768. Keep controls in the central 4:3 safe area.
- Consume `menu_in`, never raw SDL keys/buttons. Every custom button needs a touch hitbox.

## Switch

Full table: [`docs/platforms/SWITCH.md`](../platforms/SWITCH.md) §7.
- Keep the 8 MB main-thread stack (`__nx_main_thread_stack_size`) for `phys_rc.c`.
- Keep `__wrap_rename` and `recover_stranded_tmp_saves` (save safety); `stat()` before probing optional files; `randomGet()` for RNG.
- Forwarder safety in `main_switch.c`: never fall back to `super3dx*` folders; default to `sdmc:/switch/Fura3DXPlus/`.
- Switch: touch comes from libnx (`main_switch.c`, `WMMT_DK`); renderer is `platform/switch/dkgl.c` (deko3d GLES2 shim). Descriptor limits: `MAX_TEX 16384`, `MAX_SAMPLERS 256` (deduplicated, `dk_tex.samp_id`).

## Feature guides

Whenever a new feature or subsystem **works** — or when a feature is researched and verified to be **theoretically possible** (e.g., an architecture/feasibility design worth preserving for future work or other Super3DX+ forks) — **create or update its own dedicated Markdown guide under `docs/`**:

- Keep each feature in its own focused file under `docs/features/` (e.g., `docs/features/LOCAL_MULTIPLAYER.md`, `docs/features/CAMERA_MODES.md`, `docs/features/DLC_SYSTEM.md`) and platform guides under `docs/platforms/` rather than burying unrelated systems inside a single giant doc.
- Document architecture, key files & symbols, platform invariants, drop-in fork porting steps, and verification commands (and clearly label status as **Implemented & Verified** vs. **Theoretical / Planned** when documenting a researched design).
- Always use **repo-relative links** inside `docs/*.md` and cross-link every new guide from `README.md`, `AGENTS.md`, and `docs/ARCHITECTURE.md`.

## Area invariants

- Upstream sync is a content sync (unrelated histories): last synced upstream commit `67271f7` (`v1.3.2` and the Termux fix after it). Next time diff from that commit. Upstream's tag names clash with ours: the `upstream` remote is set to `--no-tags`, and the old upstream tags are kept as `upstream/v1.x.y`.
- Fura sprite ids in `menu_extra.bin` are `EX_DISC+30..33` and `EX_TITLE+60..63` (upstream uses the lower ones).
- STUN / TURN / punch packets go only on the main host socket `H.fd`, never `H.zt_fd`.
- `src/phys/rc_fn.h` is generated (`tools/recomp/mkrcfn.py`, game-derived addresses): never commit. A `phys_rc.o` must be rebuilt when `rc_runtime.h` or `rc_fn.h` change (the build scripts check this), or NATIVE custom-map physics silently does nothing.
- `src/fura_discs_bin.h` is generated (`python3 tools/pack_fura_discs.py --gen-header src/fura_discs_bin.h`) from original PIL art (no arcade content) and tracked. Regenerate if disc/title art changes.
